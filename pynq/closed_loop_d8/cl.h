/* cl.h - shared interface for the closed-loop library (libcl.so).
 *
 * Skeleton drafted with AI assistance (Claude) - disclose in the report.
 * P2's kernel (fcs_mpc.cpp) and P4's plant (motor.c) are used unchanged.
 *
 * Two controller backends with the same functions:
 *   sw_*  - P2's fcs_mpc() compiled for the ARM  (architecture A)
 *   hw_*  - the D8 IP in the PL over AXI-Lite    (architecture D8)
 */
#ifndef CL_H
#define CL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Sizes of the D8 build (from xfcs_mpc_hw.h: X depth 48, PAR depth 64, W depth 5) */
#define CL_MAX_JOINTS 8
#define CL_N_X        6
#define CL_N_PAR      8
#define CL_N_W        5

/* Times for one controller call, in timer ticks (see timer_hz()) */
typedef struct {
    uint32_t write;       /* x (+ scalars) register writes          */
    uint32_t start_done;  /* AP_START write .. AP_DONE seen          */
    uint32_t read;        /* idx_out + cost_out register reads       */
} ctrl_times_t;

/* ---- timer (cl_timer.c) ---------------------------------------------- */
int      timer_init(void);    /* 0 = global timer mapped, 1 = clock_gettime fallback */
uint32_t timer_now(void);
double   timer_hz(void);      /* 325e6 for the A9 global timer, 1e9 for the fallback */

/* ---- hardware backend (cl_hw.c) -------------------------------------- */
int  hw_open(uint32_t base_addr);           /* 0 on success */
void hw_close(void);
int  hw_load_params(const float par[][CL_N_PAR], const float w[CL_N_W], int n_joints);
int  hw_call(const float x[][CL_N_X], const uint8_t prev_init[CL_MAX_JOINTS],
             int n_joints, int reset,
             uint8_t idx_out[CL_MAX_JOINTS], float cost_out[CL_MAX_JOINTS],
             ctrl_times_t *t);              /* 0 on success, -1 on AP_DONE timeout */

/* ---- software backend (cl_sw.cpp) ------------------------------------ */
int  sw_load_params(const float par[][CL_N_PAR], const float w[CL_N_W], int n_joints);
int  sw_call(const float x[][CL_N_X], const uint8_t prev_init[CL_MAX_JOINTS],
             int n_joints, int reset,
             uint8_t idx_out[CL_MAX_JOINTS], float cost_out[CL_MAX_JOINTS],
             ctrl_times_t *t);

/* ---- closed loop (cl_loop.cpp) - called from Python via ctypes ------- */
#define CL_LOG_FIELDS    5   /* per step, per joint: we, id, iq, idx, cost          */
#define CL_TIMING_FIELDS 7   /* per step: prepare, write, start_done, read, plant,
                                total, param_write (ticks)                         */
#define CL_BACKEND_SW 0
#define CL_BACKEND_HW 1

/* log:    n_steps * n_joints * CL_LOG_FIELDS floats
 * timing: n_steps * CL_TIMING_FIELDS uint32
 * returns 0 on success, negative on error */
int    cl_run(int backend, int n_joints, int n_steps, uint32_t base_addr,
              float *log, uint32_t *timing);
double cl_timer_hz(void);
double cl_ts(void);          /* control period in seconds */

#ifdef __cplusplus
}
#endif
#endif
