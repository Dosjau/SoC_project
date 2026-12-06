#include <stdint.h>

enum {
    SAMPLE_COUNT = 128,
    MEASURED_REPEATS = 5,
    MAX_JOINTS = 4,
    TIMEOUT_TICKS = 650000,
    RESULT_MAGIC = 0x4d504342,
    AP_CTRL = 0x00,
    PREV_INIT = 0x10,
    IDX_OUT = 0x18,
    WEIGHTS = 0x20,
    COST_OUT = 0x40,
    N_JOINTS = 0x50,
    RESET = 0x58,
    INPUTS = 0x80,
    PARAMETERS = 0x100,
    AP_START = 1u,
    AP_DONE = 2u,
    AP_IDLE = 4u
};

struct Vector {
    uint32_t input[6];
    uint32_t expected_indices;
    uint32_t expected_cost;
};

#include "vectors.inc"

struct Row {
    uint32_t start_to_done_ticks;
    uint32_t step_ticks;
    uint32_t indices;
    uint32_t costs[MAX_JOINTS];
};

struct BenchmarkLog {
    uint32_t magic;
    uint32_t status;
    uint32_t sample_count;
    uint32_t repeats;
    uint32_t records_written;
    uint32_t failed_repeat;
    uint32_t failed_sample;
    uint32_t expected_indices;
    uint32_t actual_indices;
    uint32_t expected_cost;
    uint32_t actual_cost;
    uint32_t failed_slot;
    uint32_t arm_pll_ctrl;
    uint32_t arm_clk_ctrl;
    uint32_t fpga0_clk_ctrl;
    uint32_t timer_ctrl;
    uint32_t clk_621_true;
    uint32_t sctlr;
    uint32_t active_joints;
    struct Row rows[SAMPLE_COUNT * MEASURED_REPEATS];
};

_Static_assert(sizeof(vectors) / sizeof(*vectors) == SAMPLE_COUNT, "wrong sample count");
_Static_assert(sizeof(struct Row) == 28, "host row layout");
_Static_assert(__builtin_offsetof(struct BenchmarkLog, rows) == 76, "host header layout");

__attribute__((section(".results"), used)) static volatile struct BenchmarkLog log_data;

static inline void data_barrier(void)
{
    __asm__ volatile ("dsb sy" ::: "memory");
}

static inline uint32_t timer_ticks(void)
{
    uint32_t ticks;
    data_barrier();
    ticks = *(volatile uint32_t *)0xf8f00200u;
    __asm__ volatile ("isb" ::: "memory");
    return ticks;
}

static inline volatile uint32_t *reg(unsigned offset)
{
    return (volatile uint32_t *)(0x40000000u + offset);
}

unsigned run_benchmark(unsigned joints)
{
    log_data.magic = 0;
    log_data.status = 0;
    log_data.sample_count = SAMPLE_COUNT;
    log_data.repeats = MEASURED_REPEATS;
    log_data.records_written = 0;
    log_data.failed_repeat = 0;
    log_data.failed_sample = 0;
    log_data.failed_slot = 0;
    log_data.expected_indices = 0;
    log_data.actual_indices = 0;
    log_data.expected_cost = 0;
    log_data.actual_cost = 0;
    log_data.active_joints = joints;
    if (joints < 1 || joints > MAX_JOINTS) {
        return 6;
    }
    log_data.arm_pll_ctrl = *(volatile uint32_t *)0xf8000100u;
    log_data.arm_clk_ctrl = *(volatile uint32_t *)0xf8000120u;
    log_data.fpga0_clk_ctrl = *(volatile uint32_t *)0xf8000170u;
    log_data.timer_ctrl = *(volatile uint32_t *)0xf8f00208u;
    log_data.clk_621_true = *(volatile uint32_t *)0xf80001c4u;
    uint32_t sctlr;
    __asm__ volatile ("mrc p15, 0, %0, c1, c0, 0" : "=r"(sctlr));
    log_data.sctlr = sctlr;
    if ((log_data.timer_ctrl & 0x0000ff01u) != 1u ||
        (log_data.arm_pll_ctrl & 0x0007f011u) != 0x0001a000u ||
        (log_data.arm_clk_ctrl & 0x00003f30u) != 0x00000200u ||
        (log_data.fpga0_clk_ctrl & 0x03f03f30u) != 0x00200500u ||
        (log_data.clk_621_true & 1u) != 1u ||
        (sctlr & ((1u << 28) | 0x1005u)) != 0x1005u) {
        return 1;
    }

    *reg(PREV_INIT) = 0x01010101u;
    *reg(N_JOINTS) = joints;
    for (unsigned i = 0; i < 5; ++i) {
        reg(WEIGHTS)[i] = weights[i];
    }
    for (unsigned joint = 0; joint < joints; ++joint) {
        for (unsigned i = 0; i < 8; ++i) {
            reg(PARAMETERS)[joint * 8 + i] = parameters[i];
        }
    }
    data_barrier();

    const uint32_t index_mask = UINT32_MAX >> (8 * (MAX_JOINTS - joints));
    // The full first replay warms the instruction cache and is validated too.
    for (unsigned repeat = 0; repeat <= MEASURED_REPEATS; ++repeat) {
        for (unsigned k = 0; k < SAMPLE_COUNT; ++k) {
            const struct Vector *vector = &vectors[k];
            uint32_t costs[MAX_JOINTS] = {0};
            log_data.failed_repeat = repeat;
            log_data.failed_sample = k;
            uint32_t step_begin = timer_ticks();
            if ((*reg(AP_CTRL) & AP_IDLE) == 0) {
                return 2;
            }
            for (unsigned joint = 0; joint < joints; ++joint) {
                for (unsigned i = 0; i < 6; ++i) {
                    reg(INPUTS)[joint * 6 + i] = vector->input[i];
                }
            }
            *reg(RESET) = (k == 0);
            uint32_t start = timer_ticks();
            *reg(AP_CTRL) = AP_START;
            while ((*reg(AP_CTRL) & AP_DONE) == 0) {
                if (timer_ticks() - start > TIMEOUT_TICKS) {
                    return 3;
                }
            }
            uint32_t done = timer_ticks();
            uint32_t indices = *reg(IDX_OUT);
            for (unsigned joint = 0; joint < joints; ++joint) {
                costs[joint] = reg(COST_OUT)[joint];
            }
            uint32_t step_end = timer_ticks();

            indices &= index_mask;
            uint32_t expected_indices = vector->expected_indices & index_mask;
            if (indices != expected_indices) {
                log_data.expected_indices = expected_indices;
                log_data.actual_indices = indices;
                return 4;
            }
            for (unsigned joint = 0; joint < joints; ++joint) {
                if (costs[joint] != vector->expected_cost) {
                    log_data.failed_slot = joint;
                    log_data.expected_cost = vector->expected_cost;
                    log_data.actual_cost = costs[joint];
                    return 5;
                }
            }
            if (repeat != 0) {
                volatile struct Row *row = &log_data.rows[log_data.records_written];
                row->start_to_done_ticks = done - start;
                row->step_ticks = step_end - step_begin;
                row->indices = indices;
                for (unsigned joint = 0; joint < MAX_JOINTS; ++joint) {
                    row->costs[joint] = costs[joint];
                }
                ++log_data.records_written;
            }
        }
    }
    return 0;
}

void publish_result(unsigned status)
{
    log_data.status = status;
    data_barrier();
    log_data.magic = RESULT_MAGIC;
    // The host reads and restores this OCM window through the debug AP.
    // DCCIMVAC writes back and invalidates each Cortex-A9 32-byte line.
    for (uint32_t address = 0xffff1000u; address < 0xffffc000u; address += 32) {
        __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(address) : "memory");
    }
    data_barrier();
}
