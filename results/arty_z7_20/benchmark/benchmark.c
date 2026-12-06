#include <stdint.h>

#if defined(FCS_MPC_BENCH_D8_MIXED) && !defined(FCS_MPC_BENCH_D8)
#error "The mixed benchmark requires the D8 register map"
#endif

#ifdef FCS_MPC_BENCH_D8
#include "xfcs_mpc_hw.h"
#endif

enum {
#ifdef FCS_MPC_BENCH_D8_MIXED
    SAMPLE_COUNT = 64,
#else
    SAMPLE_COUNT = 128,
#endif
#ifdef FCS_MPC_BENCH_D8
#ifdef FCS_MPC_BENCH_D8_MIXED
    MEASURED_REPEATS = 5,
#else
    MEASURED_REPEATS = 3,
#endif
    MAX_JOINTS = 8,
    AP_CTRL = XFCS_MPC_CTRL_ADDR_AP_CTRL,
    PREV_INIT = XFCS_MPC_CTRL_ADDR_PREV_INIT_BASE,
    IDX_OUT = XFCS_MPC_CTRL_ADDR_IDX_OUT_BASE,
    WEIGHTS = XFCS_MPC_CTRL_ADDR_W_BASE,
    COST_OUT = XFCS_MPC_CTRL_ADDR_COST_OUT_BASE,
    N_JOINTS = XFCS_MPC_CTRL_ADDR_N_JOINTS_DATA,
    RESET = XFCS_MPC_CTRL_ADDR_RESET_DATA,
    INPUTS = XFCS_MPC_CTRL_ADDR_X_BASE,
    PARAMETERS = XFCS_MPC_CTRL_ADDR_PAR_BASE,
#else
    MEASURED_REPEATS = 5,
    MAX_JOINTS = 4,
    AP_CTRL = 0x00,
    PREV_INIT = 0x10,
    IDX_OUT = 0x18,
    WEIGHTS = 0x20,
    COST_OUT = 0x40,
    N_JOINTS = 0x50,
    RESET = 0x58,
    INPUTS = 0x80,
    PARAMETERS = 0x100,
#endif
    TIMEOUT_TICKS = 650000,
    RESULT_MAGIC = 0x4d504342,
    AP_START = 1u,
    AP_DONE = 2u,
    AP_IDLE = 4u
};

struct Vector {
#ifdef FCS_MPC_BENCH_D8_MIXED
    uint32_t input[MAX_JOINTS][6];
    uint32_t expected_indices[2];
    uint32_t expected_cost[MAX_JOINTS];
#else
    uint32_t input[6];
    uint32_t expected_indices;
    uint32_t expected_cost;
#endif
};

#ifdef FCS_MPC_BENCH_D8_MIXED
#include "vectors_d8_mixed.inc"
#else
#include "vectors.inc"
#endif

struct Row {
    uint32_t start_to_done_ticks;
    uint32_t step_ticks;
    uint32_t indices;
#ifdef FCS_MPC_BENCH_D8
    uint32_t indices_high;
#endif
    uint32_t costs[MAX_JOINTS];
#ifdef FCS_MPC_BENCH_D8_MIXED
    uint32_t retained_indices[2];
#endif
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
#ifdef FCS_MPC_BENCH_D8_MIXED
    uint32_t history_checks;
#endif
    struct Row rows[SAMPLE_COUNT * MEASURED_REPEATS];
};

_Static_assert(sizeof(vectors) / sizeof(*vectors) == SAMPLE_COUNT, "wrong sample count");
#ifdef FCS_MPC_BENCH_D8_MIXED
_Static_assert(sizeof(struct Row) == 56, "mixed D8 host row layout");
_Static_assert(__builtin_offsetof(struct BenchmarkLog, rows) == 80, "mixed D8 host header layout");
#elif defined(FCS_MPC_BENCH_D8)
_Static_assert(sizeof(struct Row) == 48, "D8 host row layout");
#else
_Static_assert(sizeof(struct Row) == 28, "host row layout");
#endif
#ifdef FCS_MPC_BENCH_D8
_Static_assert(XFCS_MPC_CTRL_DEPTH_PREV_INIT == 8, "eight initial indices");
_Static_assert(XFCS_MPC_CTRL_DEPTH_IDX_OUT == 8, "eight output indices");
#endif
#ifndef FCS_MPC_BENCH_D8_MIXED
_Static_assert(__builtin_offsetof(struct BenchmarkLog, rows) == 76, "host header layout");
#endif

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

#ifdef FCS_MPC_BENCH_D8_MIXED
static unsigned check_history(const uint32_t expected[2], unsigned reset,
                              uint32_t retained[2])
{
    if ((*reg(AP_CTRL) & AP_IDLE) == 0) {
        return 2;
    }
    for (unsigned i = 0; i < 5; ++i) {
        reg(WEIGHTS)[i] = 0;
    }
    const uint32_t neutral_input[6] = {0, 0, 0, 0, 0x3f800000u, 0};
    for (unsigned joint = 0; joint < MAX_JOINTS; ++joint) {
        for (unsigned i = 0; i < 6; ++i) {
            reg(INPUTS)[joint * 6 + i] = neutral_input[i];
        }
    }
    *reg(RESET) = reset;
    const uint32_t start = timer_ticks();
    *reg(AP_CTRL) = AP_START;
    while ((*reg(AP_CTRL) & AP_DONE) == 0) {
        if (timer_ticks() - start > TIMEOUT_TICKS) {
            return 7;
        }
    }
    for (unsigned bank = 0; bank < 2; ++bank) {
        retained[bank] = reg(IDX_OUT)[bank];
        if (retained[bank] != expected[bank]) {
            log_data.failed_slot = bank * 4;
            log_data.expected_indices = expected[bank];
            log_data.actual_indices = retained[bank];
            return 8;
        }
    }
    for (unsigned joint = 0; joint < MAX_JOINTS; ++joint) {
        const uint32_t cost = reg(COST_OUT)[joint];
        if (cost != 0) {
            log_data.failed_slot = joint;
            log_data.expected_cost = 0;
            log_data.actual_cost = cost;
            return 9;
        }
    }
    for (unsigned i = 0; i < 5; ++i) {
        reg(WEIGHTS)[i] = weights[i];
    }
    return 0;
}
#endif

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
#ifdef FCS_MPC_BENCH_D8_MIXED
    log_data.history_checks = 0;
#endif
#ifdef FCS_MPC_BENCH_D8
    if (joints != MAX_JOINTS) {
#else
    if (joints < 1 || joints > MAX_JOINTS) {
#endif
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
#ifdef FCS_MPC_BENCH_D8
    *reg(PREV_INIT + 4) = 0x01010101u;
#endif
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

#ifdef FCS_MPC_BENCH_D8_MIXED
    const uint32_t reset_indices[2] = {0x04030201u, 0x08070605u};
    reg(PREV_INIT)[0] = reset_indices[0];
    reg(PREV_INIT)[1] = reset_indices[1];
    uint32_t reset_readback[2];
    const unsigned reset_status = check_history(reset_indices, 1, reset_readback);
    if (reset_status != 0) {
        return reset_status;
    }
    reg(PREV_INIT)[0] = seeds[0];
    reg(PREV_INIT)[1] = seeds[1];
#endif

#ifndef FCS_MPC_BENCH_D8
    const uint32_t index_mask = UINT32_MAX >> (8 * (MAX_JOINTS - joints));
#endif
    // The full first replay warms the instruction cache and is validated too.
    for (unsigned repeat = 0; repeat <= MEASURED_REPEATS; ++repeat) {
        for (unsigned k = 0; k < SAMPLE_COUNT; ++k) {
            const struct Vector *vector = &vectors[k];
#ifdef FCS_MPC_BENCH_D8
            uint32_t costs[MAX_JOINTS];
#else
            uint32_t costs[MAX_JOINTS] = {0};
#endif
            log_data.failed_repeat = repeat;
            log_data.failed_sample = k;
            uint32_t step_begin = timer_ticks();
            if ((*reg(AP_CTRL) & AP_IDLE) == 0) {
                return 2;
            }
            for (unsigned joint = 0; joint < joints; ++joint) {
#ifdef FCS_MPC_BENCH_D8_MIXED
                const uint32_t *input = vector->input[joint];
#else
                const uint32_t *input = vector->input;
#endif
                for (unsigned i = 0; i < 6; ++i) {
                    reg(INPUTS)[joint * 6 + i] = input[i];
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
#ifdef FCS_MPC_BENCH_D8
            uint32_t indices_high = *reg(IDX_OUT + 4);
#endif
            for (unsigned joint = 0; joint < joints; ++joint) {
                costs[joint] = reg(COST_OUT)[joint];
            }
            uint32_t step_end = timer_ticks();

#ifdef FCS_MPC_BENCH_D8
#ifdef FCS_MPC_BENCH_D8_MIXED
            uint32_t expected_indices = vector->expected_indices[0];
            uint32_t expected_indices_high = vector->expected_indices[1];
#else
            uint32_t expected_indices = vector->expected_indices;
            uint32_t expected_indices_high = expected_indices;
#endif
            if (indices_high != expected_indices_high) {
                log_data.failed_slot = 4;
                log_data.expected_indices = expected_indices_high;
                log_data.actual_indices = indices_high;
                return 4;
            }
#else
            indices &= index_mask;
            uint32_t expected_indices = vector->expected_indices & index_mask;
#endif
            if (indices != expected_indices) {
                log_data.expected_indices = expected_indices;
                log_data.actual_indices = indices;
                return 4;
            }
            for (unsigned joint = 0; joint < joints; ++joint) {
#ifdef FCS_MPC_BENCH_D8_MIXED
                const uint32_t expected_cost = vector->expected_cost[joint];
#else
                const uint32_t expected_cost = vector->expected_cost;
#endif
                if (costs[joint] != expected_cost) {
                    log_data.failed_slot = joint;
                    log_data.expected_cost = expected_cost;
                    log_data.actual_cost = costs[joint];
                    return 5;
                }
            }
#ifdef FCS_MPC_BENCH_D8_MIXED
            uint32_t retained[2];
            const unsigned history_status = check_history(vector->expected_indices, 0, retained);
            if (history_status != 0) {
                return history_status;
            }
            ++log_data.history_checks;
#endif
            if (repeat != 0) {
                volatile struct Row *row = &log_data.rows[log_data.records_written];
                row->start_to_done_ticks = done - start;
                row->step_ticks = step_end - step_begin;
                row->indices = indices;
#ifdef FCS_MPC_BENCH_D8
                row->indices_high = indices_high;
#endif
                for (unsigned joint = 0; joint < MAX_JOINTS; ++joint) {
                    row->costs[joint] = costs[joint];
                }
#ifdef FCS_MPC_BENCH_D8_MIXED
                row->retained_indices[0] = retained[0];
                row->retained_indices[1] = retained[1];
#endif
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
