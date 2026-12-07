// cl_sw.cpp - software backend: P2's fcs_mpc() compiled for the ARM (arch A).
//
// Compile the kernel with the SAME joint-count define as P2's D8 export
// (check scripts/run_single_joint_csim.ps1 for what -Joints 8 passes),
// so MAX_JOINTS == 8 here and the array shapes match the D8 IP.
//
// Skeleton drafted with AI assistance (Claude) - disclose in the report.

#include <cstring>
#include "cl.h"
#include "../../hls/axi_lite/fcs_mpc.h"   // TODO: path to P2's hls/axi_lite/fcs_mpc.h

static_assert(MAX_JOINTS == CL_MAX_JOINTS, "kernel not built with MAX_JOINTS=8 (D8)");
static_assert(N_X   == CL_N_X,   "N_X mismatch with D8 register map");
static_assert(N_PAR == CL_N_PAR, "N_PAR mismatch with D8 register map");
static_assert(N_W   == CL_N_W,   "N_W mismatch with D8 register map");

static float g_par[MAX_JOINTS][N_PAR];
static float g_w[N_W];

extern "C" int sw_load_params(const float par[][CL_N_PAR], const float w[CL_N_W], int n_joints)
{
    for (int j = 0; j < n_joints; ++j)
        std::memcpy(g_par[j], par[j], sizeof g_par[j]);
    if (w) std::memcpy(g_w, w, sizeof g_w);
    return 0;
}

extern "C" int sw_call(const float x[][CL_N_X], const uint8_t prev_init[CL_MAX_JOINTS],
                       int n_joints, int reset,
                       uint8_t idx_out[CL_MAX_JOINTS], float cost_out[CL_MAX_JOINTS],
                       ctrl_times_t *t)
{
    uint32_t t0 = timer_now();
    fcs_mpc(x, g_par, g_w, prev_init, idx_out, cost_out, n_joints, reset);
    uint32_t t1 = timer_now();
    if (t) { t->write = 0; t->start_done = t1 - t0; t->read = 0; }   // whole call = compute
    return 0;
}
