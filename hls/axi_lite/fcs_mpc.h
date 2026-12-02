#ifndef SOC_PROJECT_AXI_LITE_FCS_MPC_H
#define SOC_PROJECT_AXI_LITE_FCS_MPC_H

// Local four-joint interface reconstructed from the team source.
constexpr int MAX_JOINTS = 4;
constexpr int N_STATES = 8;
enum { X_ID, X_IQ, X_WE, X_WREF, X_CT, X_ST, N_X };
enum { P_ARD, P_ARQ, P_AW, P_BIQ, P_DTL, P_KVD, P_KVQ, P_IMAX2, N_PAR };
enum { W_KW12, W_KW3, W_KID, W_KSW, W_IDREF, N_W };

// Process 1–4 slots. Reset seeds each active slot from a one-based prev_init.
// The outputs contain a one-based switching index and its total cost.
void fcs_mpc(const float x[MAX_JOINTS][N_X],
             const float par[MAX_JOINTS][N_PAR], const float w[N_W],
             const unsigned char prev_init[MAX_JOINTS],
             unsigned char idx_out[MAX_JOINTS], float cost_out[MAX_JOINTS],
             int n_joints, int reset);

#endif
