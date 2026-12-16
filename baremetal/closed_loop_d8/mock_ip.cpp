// mock_ip.cpp - emulator test only (-DCL_MOCK_IP), never part of BOOT.BIN.
// A register file in RAM with the D8 address map. AP_START runs P2's kernel on
// it, so the register offsets and byte packing in cl_hw_bare.c can be tested
// without a board. AI-assisted (Claude).
#include <cstdint>
#include <cstring>
#include "cl.h"
#include "../../hls/axi_lite/fcs_mpc.h"
#include "xfcs_mpc_hw.h"

extern "C" {
uint32_t mock_regs[0x1000 / 4] = {0x4u};        // AP_IDLE

void mock_ip_start(void)
{
    char *r = (char *)mock_regs;
    float x[8][N_X], par[8][N_PAR], w[N_W], cost[8];
    unsigned char prev[8], idx[8];
    std::memcpy(x,    r + XFCS_MPC_CTRL_ADDR_X_BASE, sizeof x);
    std::memcpy(par,  r + XFCS_MPC_CTRL_ADDR_PAR_BASE, sizeof par);
    std::memcpy(w,    r + XFCS_MPC_CTRL_ADDR_W_BASE, sizeof w);
    std::memcpy(prev, r + XFCS_MPC_CTRL_ADDR_PREV_INIT_BASE, sizeof prev);
    std::memcpy(idx,  r + XFCS_MPC_CTRL_ADDR_IDX_OUT_BASE, sizeof idx);
    std::memcpy(cost, r + XFCS_MPC_CTRL_ADDR_COST_OUT_BASE, sizeof cost);
    fcs_mpc(x, par, w, prev, idx, cost,
            (int)mock_regs[XFCS_MPC_CTRL_ADDR_N_JOINTS_DATA / 4],
            (int)mock_regs[XFCS_MPC_CTRL_ADDR_RESET_DATA / 4]);
    std::memcpy(r + XFCS_MPC_CTRL_ADDR_IDX_OUT_BASE, idx, sizeof idx);
    std::memcpy(r + XFCS_MPC_CTRL_ADDR_COST_OUT_BASE, cost, sizeof cost);
    mock_regs[0] = 0x6u;                         // AP_DONE | AP_IDLE
}
}
