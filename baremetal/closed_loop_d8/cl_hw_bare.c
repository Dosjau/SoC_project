/* cl_hw_bare.c - D8 IP over AXI-Lite without an operating system.
 *
 * Same functions and register sequence as pynq/closed_loop_d8/cl_hw.c. The only
 * differences are that the physical address is used directly (no /dev/mem) and
 * that the memory type of the AXI window can be chosen:
 *   strongly ordered - every write waits for its AXI response (BSP default, and
 *                      what Linux /dev/mem and P2's benchmark use)
 *   device           - writes are posted, still delivered in program order
 *
 * Host code drafted with AI assistance (Claude) - disclose in the report.
 */
#include <stdint.h>
#include <string.h>
#include "xil_mmu.h"
#include "cl.h"
#include "cl_bare.h"
#include "xfcs_mpc_hw.h"

#define AP_START 0x1u
#define AP_DONE  0x2u
#define AP_IDLE  0x4u

static volatile uint32_t *g_regs = 0;
static int g_last_n_joints = -1;
static int g_last_reset    = -1;

#ifdef CL_MOCK_IP                       /* emulator test only: see mock_ip.cpp */
extern uint32_t mock_regs[];
void mock_ip_start(void);
#endif

static inline void     wr32(uint32_t off, uint32_t v) { g_regs[off / 4] = v; }
static inline uint32_t rd32(uint32_t off)             { return g_regs[off / 4]; }
static inline void wrf(uint32_t off, float f)  { uint32_t u; memcpy(&u, &f, 4); wr32(off, u); }
static inline float rdf(uint32_t off) { uint32_t u = rd32(off); float f; memcpy(&f, &u, 4); return f; }

/* 8-bit arrays are packed four per 32-bit word */
static void wr_bytes(uint32_t base, const uint8_t *b, int n)
{
    for (int w = 0; w < (n + 3) / 4; ++w) {
        uint32_t word = 0;
        for (int i = 0; i < 4 && 4 * w + i < n; ++i)
            word |= (uint32_t)b[4 * w + i] << (8 * i);
        wr32(base + 4u * w, word);
    }
}

static void rd_bytes(uint32_t base, uint8_t *b, int n)
{
    for (int w = 0; w < (n + 3) / 4; ++w) {
        uint32_t word = rd32(base + 4u * w);
        for (int i = 0; i < 4 && 4 * w + i < n; ++i)
            b[4 * w + i] = (uint8_t)(word >> (8 * i));
    }
}

void hw_set_posted_writes(uint32_t base_addr, int posted)
{
#ifndef CL_MOCK_IP
    Xil_SetTlbAttributes(base_addr, posted ? 0xC06u : 0xC02u);
#else
    (void)base_addr; (void)posted;
#endif
}

int hw_open(uint32_t base_addr)
{
#ifdef CL_MOCK_IP
    (void)base_addr;
    g_regs = mock_regs;
#else
    g_regs = (volatile uint32_t *)(uintptr_t)base_addr;
#endif
    g_last_n_joints = g_last_reset = -1;
    if (!(rd32(XFCS_MPC_CTRL_ADDR_AP_CTRL) & AP_IDLE)) return -3;
    return 0;
}

void hw_close(void) { g_regs = 0; }

int hw_load_params(const float par[][CL_N_PAR], const float w[CL_N_W], int n_joints)
{
    if (!g_regs) return -1;
    for (int j = 0; j < n_joints; ++j)
        for (int k = 0; k < CL_N_PAR; ++k)
            wrf(XFCS_MPC_CTRL_ADDR_PAR_BASE + 4u * (j * CL_N_PAR + k), par[j][k]);
    if (w)
        for (int k = 0; k < CL_N_W; ++k)
            wrf(XFCS_MPC_CTRL_ADDR_W_BASE + 4u * k, w[k]);
    return 0;
}

int hw_call(const float x[][CL_N_X], const uint8_t prev_init[CL_MAX_JOINTS],
            int n_joints, int reset,
            uint8_t idx_out[CL_MAX_JOINTS], float cost_out[CL_MAX_JOINTS],
            ctrl_times_t *t)
{
    uint32_t t0 = timer_now();

    for (int i = 0; i < n_joints * CL_N_X; ++i)
        wrf(XFCS_MPC_CTRL_ADDR_X_BASE + 4u * i, (&x[0][0])[i]);
    if (reset)
        wr_bytes(XFCS_MPC_CTRL_ADDR_PREV_INIT_BASE, prev_init, CL_MAX_JOINTS);
    if (n_joints != g_last_n_joints) {
        wr32(XFCS_MPC_CTRL_ADDR_N_JOINTS_DATA, (uint32_t)n_joints);
        g_last_n_joints = n_joints;
    }
    if (reset != g_last_reset) {
        wr32(XFCS_MPC_CTRL_ADDR_RESET_DATA, (uint32_t)reset);
        g_last_reset = reset;
    }

    uint32_t t1 = timer_now();          /* the barrier in timer_now() drains posted writes */

    wr32(XFCS_MPC_CTRL_ADDR_AP_CTRL, AP_START);
#ifdef CL_MOCK_IP
    mock_ip_start();
#endif
    while (!(rd32(XFCS_MPC_CTRL_ADDR_AP_CTRL) & AP_DONE)) {
        if (timer_now() - t1 > CL_TIMER_HZ / 1000u) return -1;      /* 1 ms */
    }

    uint32_t t2 = timer_now();

    rd_bytes(XFCS_MPC_CTRL_ADDR_IDX_OUT_BASE, idx_out, n_joints);
    for (int j = 0; j < n_joints; ++j)
        cost_out[j] = rdf(XFCS_MPC_CTRL_ADDR_COST_OUT_BASE + 4u * j);

    uint32_t t3 = timer_now();

    if (t) { t->write = t1 - t0; t->start_done = t2 - t1; t->read = t3 - t2; }
    return 0;
}
