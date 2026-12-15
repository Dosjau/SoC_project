// Bare-metal closed loop: D8 IP + motor.c on the ARM, with a load step.
// Times the command delay (state -> new switch commands) and the full loop
// (command delay + motor update), both against the 31.25 us period.
// Drafted with AI assistance (Claude / Gemini)
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include "xparameters.h"
#include "xfcs_mpc.h"
#include "xil_cache.h"
#include "xtime_l.h"
#include "motor.h"

#define MAX_JOINTS  8
#define N_STATES    8
#define N_X         6
#define N_PAR       8
#define N_W         5
#define NUM_STEPS   10000
#define WARMUP      200        // first steps are not counted (cold caches)
#define LOAD_STEP   5000       // the load changes at this step
#define SETTLED     4000       // speed error before the load change is measured from here
#define LOAD_KNOWN  0          // 0: controller isn't told about the new load, 1: it is

enum { X_ID, X_IQ, X_WE, X_WREF, X_CT, X_ST };
enum { P_ARD, P_ARQ, P_AW, P_BIQ, P_DTL, P_KVD, P_KVQ, P_IMAX2 };
enum { W_KW12, W_KW3, W_KID, W_KSW, W_IDREF };

// IP index 1..8 (minus 1) -> gate command 0bABC for motor.c
static const uint8_t IDX_TO_ABC[N_STATES] = {
    0b000, 0b100, 0b110, 0b010, 0b011, 0b001, 0b101, 0b111
};

static void build_mpc_params(const struct MotorParameters *mp, float Ts,
                             float load_torque, float i_max, float par_out[N_PAR]) {
    par_out[P_ARD]   = 1.0f - (mp->stator_resistance * Ts / mp->inductance_d);
    par_out[P_ARQ]   = 1.0f - (mp->stator_resistance * Ts / mp->inductance_q);
    par_out[P_AW]    = 1.0f - (mp->friction * Ts / mp->inertia);
    par_out[P_BIQ]   = (mp->pole_pairs * Ts / mp->inertia) * 1.5f * mp->pole_pairs * mp->flux_linkage;
    par_out[P_DTL]   = (mp->pole_pairs * Ts / mp->inertia) * load_torque;
    par_out[P_KVD]   = (Ts / mp->inductance_d) * mp->dc_voltage;
    par_out[P_KVQ]   = (Ts / mp->inductance_q) * mp->dc_voltage;
    par_out[P_IMAX2] = i_max * i_max;
}

int main(void) {
    Xil_ICacheEnable();
    Xil_DCacheEnable();

    // 1. Connect to the IP
    XFcs_mpc mpc;
    int status = XFcs_mpc_Initialize(&mpc, XPAR_FCS_MPC_0_DEVICE_ID);
    if (status != XST_SUCCESS) {
        printf("ERROR: XFcs_mpc_Initialize failed (%d)\r\n", status);
        return -1;
    }

    // 2. Motor models and physical parameters
    const float Ts          = 31.25e-6f;  // 31.25 us control period (32 kHz)
    const float load_before = 0.05f;      // N*m
    const float load_after  = 0.15f;      // N*m, from LOAD_STEP
    const float i_max       = 20.0f;      // A (current limit)
    const float w_ref       = 500.0f;     // Electrical rad/s for joint 0
    const uint64_t deadline_ticks = (uint64_t)(COUNTS_PER_SECOND * 31.25e-6);
    const double   ticks_to_us    = 1e6 / (double)COUNTS_PER_SECOND;

    struct MotorParameters mp = initialize_motor_parameters();
    struct MotorState motors[MAX_JOINTS];
    float x[MAX_JOINTS][N_X]     = {0};
    float par[MAX_JOINTS][N_PAR] = {0};
    uint8_t prev_init[MAX_JOINTS] = {1, 1, 1, 1, 1, 1, 1, 1};  // all joints start in V0
    uint8_t idx_out[MAX_JOINTS] __attribute__((aligned(4))) = {0};

    // Cost function weights (same as the PYNQ closed loop)
    float w[N_W];
    w[W_KW12]  = 1.0f / 0.64f;
    w[W_KW3]   = 3.0 / 0.64f;
    w[W_KID]   = 5.0f;
    w[W_KSW]   = 0.0f;
    w[W_IDREF] = 0.0f;

    // 3. Load weights and initial state. 0 words written = wrong IP size.
    if (XFcs_mpc_Write_w_Words(&mpc, 0, (uint32_t *)w, N_W) != N_W ||
        XFcs_mpc_Write_prev_init_Bytes(&mpc, 0, (char *)prev_init, MAX_JOINTS) != MAX_JOINTS) {
        printf("ERROR: register write rejected. Is this the 8-joint IP?\r\n");
        return -1;
    }

    printf("Bare-metal closed loop, Ts = %.2f us, %d steps per run\r\n", Ts * 1e6f, NUM_STEPS);

    // 4. One closed-loop run for each number of joints
    for (int n = 1; n <= MAX_JOINTS; n++) {
        XTime t_start, t_cmd, t_end;
        uint64_t sum_cmd = 0, max_cmd = 0, sum_loop = 0, max_loop = 0;
        int missed_cmd = 0, missed_loop = 0;
        float sq_before[MAX_JOINTS] = {0}, sq_after[MAX_JOINTS] = {0};       // squared speed error
        float dev_after[MAX_JOINTS] = {0};                                   // largest speed error
        float i2_before[MAX_JOINTS] = {0}, i2_after[MAX_JOINTS] = {0};       // peak current squared

        for (int j = 0; j < n; j++) {
            motors[j] = initialize_motor();
            build_mpc_params(&mp, Ts, 0.0f, i_max, par[j]);
        }
        if (XFcs_mpc_Write_par_Words(&mpc, 0, (uint32_t *)par, n * N_PAR) != (uint32_t)(n * N_PAR)) {
            printf("ERROR: parameter write rejected. Is this the 8-joint IP?\r\n");
            return -1;
        }
        XFcs_mpc_Set_n_joints(&mpc, n);

        for (int k = 0; k < NUM_STEPS; k++) {
            const float load = (k < LOAD_STEP) ? load_before : load_after;

            // ---- Full loop starts: motor state -> command -> new motor state ----
            XTime_GetTime(&t_start);

            if (LOAD_KNOWN && k == LOAD_STEP) {
                for (int j = 0; j < n; j++) build_mpc_params(&mp, Ts, load, i_max, par[j]);
                XFcs_mpc_Write_par_Words(&mpc, 0, (uint32_t *)par, n * N_PAR);
            }
            for (int j = 0; j < n; j++) {
                x[j][X_ID]   = motors[j].current_d;
                x[j][X_IQ]   = motors[j].current_q;
                x[j][X_WE]   = motors[j].motor_speed;
                x[j][X_WREF] = w_ref * (1.0f - 0.08f * j);   // different speed per joint
                x[j][X_CT]   = cosf(motors[j].motor_angle);
                x[j][X_ST]   = sinf(motors[j].motor_angle);
            }
            XFcs_mpc_Write_x_Words(&mpc, 0, (uint32_t *)x, n * N_X);
            if (k <= 1) XFcs_mpc_Set_reset(&mpc, k == 0);    // 1 on the first step, then 0

            XFcs_mpc_Start(&mpc);
            int polls = 0;
            while (!XFcs_mpc_IsDone(&mpc)) {
                if (++polls > 1000000) {
                    printf("ERROR: IP never finished (%d joints, step %d)\r\n", n, k);
                    return -1;
                }
            }
            XFcs_mpc_Read_idx_out_Words(&mpc, 0, (uint32_t *)idx_out, (n + 3) / 4);
            XTime_GetTime(&t_cmd);                           // commands are ready

            for (int j = 0; j < n; j++) {
                if (idx_out[j] < 1 || idx_out[j] > N_STATES) {
                    printf("ERROR: index %d from joint %d (%d joints, step %d)\r\n",
                           idx_out[j], j, n, k);
                    return -1;
                }
                float v_d = 0.0f, v_q = 0.0f;
                calculate_voltages(&motors[j], &mp, IDX_TO_ABC[idx_out[j] - 1], &v_d, &v_q);
                motor_step(&motors[j], &mp, v_d, v_q, load, Ts);
            }
            XTime_GetTime(&t_end);
            // ---- Full loop ends. Everything below is bookkeeping, not timed. ----

            if (k >= WARMUP) {
                uint64_t cmd  = t_cmd - t_start;
                uint64_t loop = t_end - t_start;
                sum_cmd  += cmd;
                sum_loop += loop;
                if (cmd > max_cmd)   max_cmd = cmd;
                if (loop > max_loop) max_loop = loop;
                if (cmd > deadline_ticks)  missed_cmd++;
                if (loop > deadline_ticks) missed_loop++;
            }
            for (int j = 0; j < n; j++) {
                float err = motors[j].motor_speed - w_ref * (1.0f - 0.08f * j);
                float i2  = motors[j].current_d * motors[j].current_d +
                            motors[j].current_q * motors[j].current_q;
                if (k < LOAD_STEP) {
                    if (k >= SETTLED) sq_before[j] += err * err;
                    if (i2 > i2_before[j]) i2_before[j] = i2;
                } else {
                    sq_after[j] += err * err;
                    if (fabsf(err) > dev_after[j]) dev_after[j] = fabsf(err);
                    if (i2 > i2_after[j]) i2_after[j] = i2;
                }
            }
        }

        const int counted = NUM_STEPS - WARMUP;
        printf("\r\n=== %d joint(s) ===\r\n", n);
        printf("  command delay: avg %.2f us, max %.2f us, missed %d of %d\r\n",
               (double)sum_cmd / counted * ticks_to_us, (double)max_cmd * ticks_to_us,
               missed_cmd, counted);
        printf("  full loop:     avg %.2f us, max %.2f us, missed %d of %d\r\n",
               (double)sum_loop / counted * ticks_to_us, (double)max_loop * ticks_to_us,
               missed_loop, counted);
        printf("  joint target | speed error rad/s: RMS before, RMS after, max after | peak A: before, after\r\n");
        for (int j = 0; j < n; j++) {
            printf("  %5d %6.1f | %29.2f %10.2f %10.2f | %14.2f %6.2f\r\n",
                   j, w_ref * (1.0f - 0.08f * j),
                   sqrtf(sq_before[j] / (LOAD_STEP - SETTLED)),
                   sqrtf(sq_after[j] / (NUM_STEPS - LOAD_STEP)),
                   dev_after[j], sqrtf(i2_before[j]), sqrtf(i2_after[j]));
        }
    }
    printf("\r\nDONE\r\n");

    Xil_DCacheDisable();
    Xil_ICacheDisable();
    return 0;
}
