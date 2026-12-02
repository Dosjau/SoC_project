#ifndef SOC_PROJECT_FCS_MPC_H
#define SOC_PROJECT_FCS_MPC_H

// One sample of the preprocessed Option B controller inputs.
struct FcsMpcInput {
    float id;
    float iq;
    float we;
    float we_ref;
    float ct;
    float st;
};

struct FcsMpcParams {
    float a_rd;
    float a_rq;
    float a_w;
    float b_iq;
    float d_tl;
    float vd_scale;
    float vq_scale;
};

// Return the one-based v1 switching index. Reset restores the previous index
// to 1 before processing this sample.
int fcs_mpc(FcsMpcInput input, FcsMpcParams params, bool reset);

constexpr int fcs_mpc_joint_count = 4;

// Joint slots are stable across periods. Reset initializes all slots before
// processing this batch. Each result uses the same one-based index as fcs_mpc.
void fcs_mpc_multi4(const FcsMpcInput inputs[fcs_mpc_joint_count],
                    const FcsMpcParams params[fcs_mpc_joint_count],
                    bool reset, int indices[fcs_mpc_joint_count]);

// Two parallel datapaths process slots 0–1 and then slots 2–3.
void fcs_mpc_multi4_hybrid(const FcsMpcInput inputs[fcs_mpc_joint_count],
                          const FcsMpcParams params[fcs_mpc_joint_count],
                          bool reset, int indices[fcs_mpc_joint_count]);

#endif
