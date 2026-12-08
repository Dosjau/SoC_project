#include "fcs_mpc.h"
#include "xfcs_mpc_hw.h"

#include <stdint.h>

#ifdef __linux__
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#endif

namespace {

constexpr unsigned SLOTS = XFCS_MPC_CTRL_DEPTH_IDX_OUT;
constexpr unsigned FRAME_COUNT = 8;
constexpr unsigned MEASURED_PASSES = 6;
constexpr unsigned MAGIC = 0x4d504342;
constexpr unsigned AP_START = 1u;
constexpr unsigned AP_DONE = 2u;
constexpr unsigned AP_IDLE = 4u;

struct Frame {
    uint32_t input[MAX_JOINTS][N_X];
    unsigned char index[MAX_JOINTS];
    uint32_t cost[MAX_JOINTS];
};

#include "scale_vectors.inc"

struct Sample {
    uint32_t arm_ticks;
    uint32_t start_to_done_ticks;
    uint32_t accelerator_ticks;
};

struct Result {
    uint32_t magic, status, joint_counts, frame_count, measured_passes, checked_outputs;
    uint32_t pll, arm_clock, pl_clock, timer, clock_mode, sctlr;
    uint32_t failed_count, failed_pass, failed_frame, failed_slot;
    Sample samples[MAX_JOINTS][MEASURED_PASSES * FRAME_COUNT];
};

static_assert(MAX_JOINTS == 32 && SLOTS == 8, "capture format requires 32 jobs and 8 PL slots");
static_assert(__builtin_offsetof(Result, samples) == 64, "capture header");
static_assert(sizeof(Result) == 64 + 32 * 48 * 12, "capture size");

#ifdef __linux__
Result result;
constexpr uint32_t TIMER_HZ = 1000000000u;
volatile uint32_t *mmio;
#else
__attribute__((section(".results"), used)) volatile Result result;
constexpr uint32_t TIMER_HZ = 325000000u;
#endif

inline void barrier()
{
#if defined(__arm__) || defined(__aarch64__)
    asm volatile("dsb sy" ::: "memory");
#else
    // Keep the ARM-only validation path runnable on a Linux development host.
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}

inline uint32_t ticks()
{
    barrier();
#ifdef __linux__
    timespec stamp{};
    clock_gettime(CLOCK_MONOTONIC_RAW, &stamp);
    return uint32_t(stamp.tv_sec) * TIMER_HZ + uint32_t(stamp.tv_nsec);
#else
    const uint32_t value = *reinterpret_cast<volatile uint32_t *>(0xf8f00200u);
    asm volatile("isb" ::: "memory");
    return value;
#endif
}

inline volatile uint32_t *reg(unsigned offset)
{
#ifdef __linux__
    return mmio + offset / sizeof(uint32_t);
#else
    return reinterpret_cast<volatile uint32_t *>(0x40000000u + offset);
#endif
}

template<typename To, typename From>
To bit_cast(From value)
{
    static_assert(sizeof(To) == sizeof(From), "word size");
    To out;
    __builtin_memcpy(&out, &value, sizeof(out));
    return out;
}

void setup_accelerator()
{
    for (unsigned field = 0; field < N_W; ++field) {
        reg(XFCS_MPC_CTRL_ADDR_W_BASE)[field] = weight_bits[field];
    }
    // All Maxon windows use the same fixed motor parameters.
    for (unsigned slot = 0; slot < SLOTS; ++slot) {
        for (unsigned field = 0; field < N_PAR; ++field) {
            reg(XFCS_MPC_CTRL_ADDR_PAR_BASE)[slot * N_PAR + field] = parameter_bits[field];
        }
    }
    barrier();
}

bool run_fpga(const Frame &frame, unsigned count, bool first_frame,
              unsigned char history[MAX_JOINTS], uint32_t costs[MAX_JOINTS],
              uint32_t &start_to_done)
{
    const bool swapped_slots = count > SLOTS;
    auto *ctrl = reg(XFCS_MPC_CTRL_ADDR_AP_CTRL);
    for (unsigned base = 0; base < count; base += SLOTS) {
        const unsigned active = count - base < SLOTS ? count - base : SLOTS;
        if ((*ctrl & AP_IDLE) == 0) {
            return false;
        }
        if (swapped_slots) {
            *reg(XFCS_MPC_CTRL_ADDR_N_JOINTS_DATA) = active;
        }
        for (unsigned slot = 0; slot < active; ++slot) {
            for (unsigned field = 0; field < N_X; ++field) {
                reg(XFCS_MPC_CTRL_ADDR_X_BASE)[slot * N_X + field] = frame.input[base + slot][field];
            }
        }
        if (swapped_slots) {
            for (unsigned start = 0; start < active; start += 4) {
                uint32_t packed = 0;
                for (unsigned slot = start; slot < active && slot < start + 4; ++slot) {
                    packed |= uint32_t(history[base + slot]) << (8 * (slot - start));
                }
                reg(XFCS_MPC_CTRL_ADDR_PREV_INIT_BASE)[start / 4] = packed;
            }
        }
        *reg(XFCS_MPC_CTRL_ADDR_RESET_DATA) = first_frame || swapped_slots;
        const uint32_t start = ticks();
        *ctrl = AP_START;
        while ((*ctrl & AP_DONE) == 0) {
            if (ticks() - start > TIMER_HZ / 100u) {
                return false;
            }
        }
        start_to_done += ticks() - start;
        for (unsigned start_slot = 0; start_slot < active; start_slot += 4) {
            const uint32_t packed = reg(XFCS_MPC_CTRL_ADDR_IDX_OUT_BASE)[start_slot / 4];
            for (unsigned slot = start_slot; slot < active && slot < start_slot + 4; ++slot) {
                history[base + slot] = static_cast<unsigned char>(packed >> (8 * (slot - start_slot)));
                costs[base + slot] = reg(XFCS_MPC_CTRL_ADDR_COST_OUT_BASE)[slot];
            }
        }
    }
    return true;
}

bool read_clocks()
{
#ifdef __linux__
    result.timer = TIMER_HZ;
    return true;
#else
    result.pll = *reinterpret_cast<volatile uint32_t *>(0xf8000100u);
    result.arm_clock = *reinterpret_cast<volatile uint32_t *>(0xf8000120u);
    result.pl_clock = *reinterpret_cast<volatile uint32_t *>(0xf8000170u);
    result.timer = *reinterpret_cast<volatile uint32_t *>(0xf8f00208u);
    result.clock_mode = *reinterpret_cast<volatile uint32_t *>(0xf80001c4u);
    uint32_t sctlr;
    asm volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(sctlr));
    result.sctlr = sctlr;
    return (result.timer & 0x0000ff01u) == 1u &&
           (result.pll & 0x0007f011u) == 0x0001a000u &&
           (result.arm_clock & 0x00003f30u) == 0x00000200u &&
           (result.pl_clock & 0x03f03f30u) == 0x00200500u &&
           (result.clock_mode & 1u) == 1u &&
           (sctlr & ((1u << 28) | 0x1005u)) == 0x1005u;
#endif
}

unsigned run_sweep(unsigned count_limit, bool include_fpga)
{
    result.magic = 0;
    result.status = 0;
    result.joint_counts = count_limit;
    result.frame_count = FRAME_COUNT;
    result.measured_passes = MEASURED_PASSES;
    result.checked_outputs = 0;
    if (count_limit != MAX_JOINTS || !read_clocks()) {
        return 1;
    }
    if (include_fpga) {
        setup_accelerator();
    }

    float input[MAX_JOINTS][N_X], parameters[MAX_JOINTS][N_PAR], weights[N_W];
    for (unsigned field = 0; field < N_W; ++field) {
        weights[field] = bit_cast<float>(weight_bits[field]);
    }
    for (unsigned joint = 0; joint < count_limit; ++joint) {
        for (unsigned field = 0; field < N_PAR; ++field) {
            parameters[joint][field] = bit_cast<float>(parameter_bits[field]);
        }
    }

    for (unsigned count = 1; count <= count_limit; ++count) {
        if (include_fpga && count <= SLOTS) {
            *reg(XFCS_MPC_CTRL_ADDR_N_JOINTS_DATA) = count;
            for (unsigned start = 0; start < count; start += 4) {
                uint32_t packed = 0;
                for (unsigned slot = start; slot < count && slot < start + 4; ++slot) {
                    packed |= uint32_t(seeds[slot]) << (8 * (slot - start));
                }
                reg(XFCS_MPC_CTRL_ADDR_PREV_INIT_BASE)[start / 4] = packed;
            }
            barrier();
        }
        for (unsigned pass = 0; pass <= MEASURED_PASSES; ++pass) {
            unsigned char history[MAX_JOINTS], indices[MAX_JOINTS];
            float arm_cost[MAX_JOINTS];
            uint32_t fpga_cost[MAX_JOINTS];
            for (unsigned joint = 0; joint < count; ++joint) {
                history[joint] = seeds[joint];
            }
            for (unsigned k = 0; k < FRAME_COUNT; ++k) {
                const Frame &frame = frames[k];
                result.failed_count = count;
                result.failed_pass = pass;
                result.failed_frame = k;
                result.failed_slot = 0;
                for (unsigned joint = 0; joint < count; ++joint) {
                    for (unsigned field = 0; field < N_X; ++field) {
                        input[joint][field] = bit_cast<float>(frame.input[joint][field]);
                    }
                }
                const uint32_t arm_start = ticks();
                fcs_mpc(input, parameters, weights, seeds, indices, arm_cost, count, k == 0);
                const uint32_t arm = ticks() - arm_start;

                uint32_t start_to_done = 0;
                uint32_t fpga = 0;
                if (include_fpga) {
                    const uint32_t fpga_start = ticks();
                    const bool complete = run_fpga(frame, count, k == 0, history, fpga_cost, start_to_done);
                    fpga = ticks() - fpga_start;
                    if (!complete) {
                        return 2;
                    }
                }
                for (unsigned joint = 0; joint < count; ++joint) {
                    if (indices[joint] != frame.index[joint] ||
                        bit_cast<uint32_t>(arm_cost[joint]) != frame.cost[joint]) {
                        result.failed_slot = joint;
                        return 3;
                    }
                    if (include_fpga &&
                        (history[joint] != frame.index[joint] || fpga_cost[joint] != frame.cost[joint])) {
                        result.failed_slot = joint;
                        return 4;
                    }
                }
                if (pass > 0) {
                    result.checked_outputs += count;
                    volatile Sample &sample = result.samples[count - 1][(pass - 1) * FRAME_COUNT + k];
                    sample.arm_ticks = arm;
                    sample.start_to_done_ticks = start_to_done;
                    sample.accelerator_ticks = fpga;
                }
            }
        }
    }
    return 0;
}

} // namespace

extern "C" unsigned run_scale(unsigned count_limit)
{
    return run_sweep(count_limit, true);
}

#ifdef __linux__
int main(int argc, char **argv)
{
    const bool arm_only = argc == 3 && std::strcmp(argv[1], "--arm-only") == 0;
    if (!arm_only && (argc != 2 || argv[1][0] == '-')) {
        std::fprintf(stderr, "Usage: %s [--arm-only] CAPTURE.bin\n", argv[0]);
        return 2;
    }
    if (arm_only) {
        result.status = run_sweep(MAX_JOINTS, false);
        result.clock_mode = 1;
    } else {
        constexpr size_t map_size = 4096;
        const int fd = open("/dev/mem", O_RDWR | O_SYNC);
        if (fd < 0) {
            std::perror("open /dev/mem");
            return 1;
        }
        void *mapped = mmap(nullptr, map_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0x40000000);
        close(fd);
        if (mapped == MAP_FAILED) {
            std::perror("mmap accelerator registers");
            return 1;
        }
        mmio = static_cast<volatile uint32_t *>(mapped);
        result.status = run_scale(MAX_JOINTS);
        munmap(mapped, map_size);
    }
    result.magic = MAGIC;

    std::FILE *out = std::fopen(argv[arm_only ? 2 : 1], "wb");
    if (!out) {
        std::perror("open result");
        return 1;
    }
    const bool saved = std::fwrite(&result, sizeof(result), 1, out) == 1;
    const bool closed = std::fclose(out) == 0;
    if (!saved || !closed) {
        std::fprintf(stderr, "Could not write complete result\n");
        return 1;
    }
    std::printf("BENCH_STATUS %u\n", result.status);
    return result.status == 0 ? 0 : 1;
}
#else
extern "C" void publish_result(unsigned status)
{
    result.status = status;
    barrier();
    result.magic = MAGIC;
    for (uint32_t address = 0xffff1000u; address < 0xffffc000u; address += 32) {
        asm volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(address) : "memory");
    }
    barrier();
}
#endif
