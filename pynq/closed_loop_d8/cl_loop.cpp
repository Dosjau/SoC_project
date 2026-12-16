// cl_loop.cpp - closed loop: FCS-MPC controller (SW = arch A, HW = D8 IP)
// driving P4's motor model, with per-phase timing.
//
// Scenario, STATE_TO_GATE and build_mpc_params are taken from the team's
// existing closed-loop test program; motor.c is used unchanged.
//
// Built two ways from the same source:
//   libcl.so  - called from the notebook through ctypes (cl_run)
//   cl_bench  - standalone timing run (-DCL_BENCH_MAIN), use with
//               sudo chrt -f 90 taskset -c 1 ./cl_bench hw 8
//
// Skeleton drafted with AI assistance (Claude) - disclose in the report.

#include <cmath>
#include <cstdint>
#include <cstring>
#include "cl.h"
#include "../../hls/axi_lite/fcs_mpc.h"   // TODO: path to P2's header (X_*, P_*, W_*, N_STATES)

extern "C" {
#include "../../arm/motor.h"
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------
static constexpr float TS       = 31.25e-6f;  // control period, 32 kHz (same as timing slides)
static constexpr int   SUBSTEPS = 10;         // plant integration sub-steps per period
static constexpr float DT       = TS / SUBSTEPS;
static constexpr float I_MAX    = 15.0f;      // over-current soft constraint [A]

// idx_out 1..8 -> packed Sa:Sb:Sc gate code for motor.c (element 0 = idx 1)
static constexpr uint8_t STATE_TO_GATE[8] = {0b000, 0b100, 0b110, 0b010,
                                             0b011, 0b001, 0b101, 0b111};

// ---------------------------------------------------------------------------
// Scenario (same profile as the existing test program)
//   0.00-0.05 s  accelerate to +500 rad/s (electrical), no load
//   0.05-0.10 s  step load torque 0.15 Nm
//   0.10-     s  reverse to -300 rad/s
// Each joint gets a slightly different speed scale so the joints follow
// different trajectories - a register/packing mix-up between joints then
// shows up immediately in the SW-vs-HW comparison.
// ---------------------------------------------------------------------------
static float speed_reference(float t, int joint)
{
    float base  = (t < 0.10f) ? 500.0f : -300.0f;
    float scale = 1.0f - 0.08f * joint;      // joint 0: 1.00 ... joint 7: 0.44
    return base * scale;
}

static float load_torque(float t) { return (t >= 0.05f) ? 0.15f : 0.0f; }

// Discretized prediction-model parameters (from the existing test program)
static void build_mpc_params(const MotorParameters &p, float Ts, float load,
                             float imax, float out[CL_N_PAR])
{
    out[P_ARD]   = 1.0f - (p.stator_resistance * Ts) / p.inductance_d;
    out[P_ARQ]   = 1.0f - (p.stator_resistance * Ts) / p.inductance_q;
    out[P_AW]    = 1.0f - (p.friction * Ts) / p.inertia;
    out[P_BIQ]   = (1.5f * p.pole_pairs * p.pole_pairs * p.flux_linkage * Ts) / p.inertia;
    out[P_DTL]   = (p.pole_pairs * Ts * load) / p.inertia;
    out[P_KVD]   = (p.dc_voltage * Ts) / p.inductance_d;
    out[P_KVQ]   = (p.dc_voltage * Ts) / p.inductance_q;
    out[P_IMAX2] = imax * imax;
}

static void build_weights(float w[CL_N_W])
{
    std::memset(w, 0, CL_N_W * sizeof(float));
    w[W_KW12]  = 1.0f;    // speed error, horizon steps 1-2
    w[W_KW3]   = 5.0f;    // terminal speed error, step 3
    w[W_KID]   = 10.0f;   // d-axis current error
    w[W_KSW]   = 2.0f;    // switching penalty
    w[W_IDREF] = 0.0f;    // id reference
}

// ---------------------------------------------------------------------------
// Backend selection
// ---------------------------------------------------------------------------
typedef int (*load_fn)(const float[][CL_N_PAR], const float[CL_N_W], int);
typedef int (*call_fn)(const float[][CL_N_X], const uint8_t[CL_MAX_JOINTS], int, int,
                       uint8_t[CL_MAX_JOINTS], float[CL_MAX_JOINTS], ctrl_times_t *);

extern "C" double cl_timer_hz(void) { timer_init(); return timer_hz(); }
extern "C" double cl_ts(void)       { return TS; }

// ---------------------------------------------------------------------------
// The closed loop
// ---------------------------------------------------------------------------
extern "C" int cl_run(int backend, int n_joints, int n_steps, uint32_t base_addr,
                      float *log, uint32_t *timing)
{
    if (n_joints < 1 || n_joints > CL_MAX_JOINTS || n_steps < 1) return -10;
    timer_init();

    load_fn load_params;
    call_fn call;
    if (backend == CL_BACKEND_HW) {
        int rc = hw_open(base_addr);
        if (rc) return -20 + rc;          // -21 /dev/mem, -22 mmap, -23 IP not idle
        load_params = hw_load_params;
        call        = hw_call;
    } else {
        load_params = sw_load_params;
        call        = sw_call;
    }

    MotorParameters params[CL_MAX_JOINTS];
    MotorState      motor[CL_MAX_JOINTS];
    for (int j = 0; j < CL_MAX_JOINTS; ++j) {
        params[j] = initialize_motor_parameters();
        motor[j]  = initialize_motor();
    }

    float   x[CL_MAX_JOINTS][CL_N_X]     = {};
    float   par[CL_MAX_JOINTS][CL_N_PAR] = {};
    float   w[CL_N_W];
    uint8_t prev_init[CL_MAX_JOINTS];
    uint8_t idx_out[CL_MAX_JOINTS]       = {};
    float   cost_out[CL_MAX_JOINTS]      = {};
    std::memset(prev_init, 1, sizeof prev_init);   // start every joint at index 1 (V0)
    build_weights(w);

    float last_load = NAN;   // forces a parameter load on step 0
    int   rc = 0;

    for (int step = 0; step < n_steps; ++step) {
        const float t    = step * TS;
        const float load = load_torque(t);
        uint32_t *tm = timing + (size_t)step * CL_TIMING_FIELDS;

        // --- parameters: only when they change (start, load step) ---------
        // Timed separately, outside the per-step phases (like P2's benchmark).
        uint32_t tp0 = timer_now();
        bool params_written = false;
        if (load != last_load) {
            for (int j = 0; j < n_joints; ++j)
                build_mpc_params(params[j], TS, load, I_MAX, par[j]);
            load_params(par, (step == 0) ? w : nullptr, n_joints);
            last_load = load;
            params_written = true;
        }
        uint32_t tp1 = timer_now();

        // --- T0: prepare inputs ----------------------------------------------
        uint32_t T0 = timer_now();
        for (int j = 0; j < n_joints; ++j) {
            x[j][X_ID]   = motor[j].current_d;
            x[j][X_IQ]   = motor[j].current_q;
            x[j][X_WE]   = motor[j].motor_speed;
            x[j][X_WREF] = speed_reference(t, j);
            x[j][X_CT]   = std::cos(motor[j].motor_angle);
            x[j][X_ST]   = std::sin(motor[j].motor_angle);
        }

        // --- T1..T4: controller call (writes / start-done / reads inside) ----
        uint32_t T1 = timer_now();
        ctrl_times_t ct = {0, 0, 0};
        if (call(x, prev_init, n_joints, step == 0 ? 1 : 0, idx_out, cost_out, &ct) != 0) {
            rc = -30;                         // AP_DONE timeout
            break;
        }
        uint32_t T4 = timer_now();

        // --- log what the controller saw and decided -------------------------
        for (int j = 0; j < n_joints; ++j) {
            float *l = log + ((size_t)step * n_joints + j) * CL_LOG_FIELDS;
            l[0] = x[j][X_WE];
            l[1] = x[j][X_ID];
            l[2] = x[j][X_IQ];
            l[3] = (float)idx_out[j];
            l[4] = cost_out[j];
        }

        // --- validate indices, then plant update ------------------------------
        for (int j = 0; j < n_joints; ++j)
            if (idx_out[j] < 1 || idx_out[j] > 8) { rc = -40 - j; break; }
        if (rc) break;

        for (int j = 0; j < n_joints; ++j) {
            uint8_t gate = STATE_TO_GATE[idx_out[j] - 1];
            for (int s = 0; s < SUBSTEPS; ++s) {
                float vd, vq;
                calculate_voltages(&motor[j], &params[j], gate, &vd, &vq);
                motor_step(&motor[j], &params[j], vd, vq, load, DT);
            }
        }
        uint32_t T5 = timer_now();

        // --- store timing (ticks) ---------------------------------------------
        tm[0] = T1 - T0;                 // prepare
        tm[1] = ct.write;                // register writes (0 for SW)
        tm[2] = ct.start_done;           // HW: start..done, SW: whole kernel call
        tm[3] = ct.read;                 // register reads (0 for SW)
        tm[4] = T5 - T4;                 // plant (motor simulation)
        tm[5] = T5 - T0;                 // total loop step
        tm[6] = params_written ? (tp1 - tp0) : 0;
    }

    if (backend == CL_BACKEND_HW) hw_close();
    return rc;
}

// ---------------------------------------------------------------------------
// Standalone timing run
// ---------------------------------------------------------------------------
#ifdef CL_BENCH_MAIN
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

static double pct(std::vector<uint32_t> v, double p)
{
    std::sort(v.begin(), v.end());
    size_t i = (size_t)std::ceil(p * v.size()) - 1;   // nearest rank
    return v[std::min(i, v.size() - 1)];
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s sw|hw n_joints [n_steps] [base_hex]\n", argv[0]);
        return 1;
    }
    int backend  = std::strcmp(argv[1], "hw") == 0 ? CL_BACKEND_HW : CL_BACKEND_SW;
    int n_joints = std::atoi(argv[2]);
    int n_steps  = argc > 3 ? std::atoi(argv[3]) : (int)(0.15f / TS);    // 150 ms
    uint32_t base = argc > 4 ? (uint32_t)std::strtoul(argv[4], nullptr, 16) : 0x40000000u;

    std::vector<float>    log((size_t)n_steps * n_joints * CL_LOG_FIELDS);
    std::vector<uint32_t> tim((size_t)n_steps * CL_TIMING_FIELDS);
    int rc = cl_run(backend, n_joints, n_steps, base, log.data(), tim.data());
    if (rc) { std::fprintf(stderr, "cl_run failed: %d\n", rc); return 2; }

    const double us = 1e6 / timer_hz();
    const int    WARMUP = 100;
    const char  *names[6] = {"prepare", "write", "start_done", "read", "plant", "total"};

    char fname[64];
    std::snprintf(fname, sizeof fname, "timing_%s_N%d.csv", argv[1], n_joints);
    FILE *f = std::fopen(fname, "w");
    std::fprintf(f, "step,prepare,write,start_done,read,plant,total,param_write\n");
    for (int s = 0; s < n_steps; ++s) {
        std::fprintf(f, "%d", s);
        for (int k = 0; k < CL_TIMING_FIELDS; ++k)
            std::fprintf(f, ",%u", tim[(size_t)s * CL_TIMING_FIELDS + k]);
        std::fprintf(f, "\n");
    }
    std::fclose(f);

    std::printf("%s N=%d, %d steps (first %d skipped), timer %.0f Hz, deadline 31.25 us\n",
                argv[1], n_joints, n_steps, WARMUP, timer_hz());
    std::printf("%-11s %9s %9s %9s\n", "phase", "median", "p99", "max");
    for (int k = 0; k < 6; ++k) {
        std::vector<uint32_t> v;
        for (int s = WARMUP; s < n_steps; ++s) v.push_back(tim[(size_t)s * CL_TIMING_FIELDS + k]);
        std::printf("%-11s %8.2fus %8.2fus %8.2fus\n", names[k],
                    pct(v, 0.5) * us, pct(v, 0.99) * us, pct(v, 1.0) * us);
    }
    std::printf("wrote %s\n", fname);
    return 0;
}
#endif
