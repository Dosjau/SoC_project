/* cl_hw.c - D8 IP over AXI-Lite from Linux user space (/dev/mem + mmap).
 *
 * Offsets come straight from the D8 package's generated header, so they are
 * never typed twice. Copy xfcs_mpc_hw.h from the D8 IP zip
 * (drivers/<ip>/src/) next to this file.
 *
 * Register layout notes (from xfcs_mpc_hw.h):
 *   x, par, w, cost_out : 32-bit words, 2D arrays row-major:
 *                         x[j][k] at X_BASE + 4*(j*CL_N_X + k)
 *   prev_init, idx_out  : 8-bit elements PACKED 4 per 32-bit word
 *                         joint j = byte (j % 4) of word (j / 4)
 *   AP_CTRL             : bit0 AP_START, bit1 AP_DONE (clear on read), bit2 AP_IDLE
 *
 * The overlay must be loaded (PL programmed) before hw_open(), otherwise the
 * accesses hang. Needs root (/dev/mem).
 *
 * Skeleton drafted with AI assistance (Claude) - disclose in the report.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "cl.h"
#include "xfcs_mpc_hw.h"

#define MAP_SIZE      0x1000u
#define AP_START      0x1u
#define AP_DONE       0x2u
#define AP_IDLE       0x4u

static volatile uint32_t *g_regs = 0;
static int g_last_n_joints = -1;       /* cache scalars: only write when they change */
static int g_last_reset    = -1;

static inline void wr32(uint32_t off, uint32_t v) { g_regs[off / 4] = v; }
static inline uint32_t rd32(uint32_t off)         { return g_regs[off / 4]; }

static inline void wrf(uint32_t off, float f)
{
    uint32_t u; memcpy(&u, &f, 4); wr32(off, u);
}
static inline float rdf(uint32_t off)
{
    uint32_t u = rd32(off); float f; memcpy(&f, &u, 4); return f;
}

/* write n bytes into a packed 8-bit array (whole 32-bit words) */
static void wr_bytes(uint32_t base, const uint8_t *b, int n)
{
    for (int w = 0; w < (n + 3) / 4; ++w) {
        uint32_t word = 0;
        for (int i = 0; i < 4 && 4 * w + i < n; ++i)
            word |= (uint32_t)b[4 * w + i] << (8 * i);
        wr32(base + 4u * w, word);
    }
}

/* read n bytes from a packed 8-bit array */
static void rd_bytes(uint32_t base, uint8_t *b, int n)
{
    for (int w = 0; w < (n + 3) / 4; ++w) {
        uint32_t word = rd32(base + 4u * w);
        for (int i = 0; i < 4 && 4 * w + i < n; ++i)
            b[4 * w + i] = (uint8_t)(word >> (8 * i));
    }
}

int hw_open(uint32_t base_addr)
{
    if (g_regs) return 0;
    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) return -1;
    void *p = mmap(0, MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, base_addr);
    close(fd);
    if (p == MAP_FAILED) return -2;
    g_regs = (volatile uint32_t *)p;
    g_last_n_joints = g_last_reset = -1;
    /* sanity: an idle, programmed IP reads AP_IDLE */
    if (!(rd32(XFCS_MPC_CTRL_ADDR_AP_CTRL) & AP_IDLE)) return -3;
    return 0;
}

void hw_close(void)
{
    if (g_regs) munmap((void *)g_regs, MAP_SIZE);
    g_regs = 0;
}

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

    /* inputs: rows 0..n_joints-1 of x are contiguous */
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

    uint32_t t1 = timer_now();

    wr32(XFCS_MPC_CTRL_ADDR_AP_CTRL, AP_START);
    const uint32_t timeout = (uint32_t)(timer_hz() * 1e-3);   /* 1 ms */
    while (!(rd32(XFCS_MPC_CTRL_ADDR_AP_CTRL) & AP_DONE)) {
        if (timer_now() - t1 > timeout) return -1;
    }

    uint32_t t2 = timer_now();

    rd_bytes(XFCS_MPC_CTRL_ADDR_IDX_OUT_BASE, idx_out, n_joints);
    for (int j = 0; j < n_joints; ++j)
        cost_out[j] = rdf(XFCS_MPC_CTRL_ADDR_COST_OUT_BASE + 4u * j);

    uint32_t t3 = timer_now();

    if (t) { t->write = t1 - t0; t->start_done = t2 - t1; t->read = t3 - t2; }
    return 0;
}
