// fcs_mpc.cpp -- multi-joint FCS-MPC core, Vitis HLS top function `fcs_mpc`.
// See fcs_mpc.h for the interface and the exactness rules.
//
// The team solver below evaluates each search tree level by level.
// The AXI-Lite top schedules the same solver on one, two, or four datapaths.
//   level 1:   8 nodes  (first switching state)
//   level 2:  64 nodes  (first two states)
//   level 3: 512 leaves (full sequences) + running minimum
// This is an exhaustive search in the MATLAB loop order with the same starting
// bound, so it returns exactly what the branch-and-bound code returns, but in a
// fixed number of clock cycles.

#include "fcs_mpc.h"

// Normalized voltage vectors, written as single(<double literal>) exactly like
// the MATLAB tables so the float values are bit-identical.
static const float ALPHA_PU[N_STATES] = {
    (float)0.0, (float)0.6666666667, (float)0.3333333333, (float)-0.3333333333,
    (float)-0.6666666667, (float)-0.3333333333, (float)0.3333333333, (float)0.0};
static const float BETA_PU[N_STATES] = {
    (float)0.0, (float)0.0, (float)0.5773502692, (float)0.5773502692,
    (float)0.0, (float)-0.5773502692, (float)-0.5773502692, (float)0.0};

// Hamming distance between switching states (number of legs that switch).
static const float SW[N_STATES][N_STATES] = {
    {0, 1, 2, 1, 2, 1, 2, 3}, {1, 0, 1, 2, 3, 2, 1, 2},
    {2, 1, 0, 1, 2, 3, 2, 1}, {1, 2, 1, 0, 1, 2, 3, 2},
    {2, 3, 2, 1, 0, 1, 2, 1}, {1, 2, 3, 2, 1, 0, 1, 2},
    {2, 1, 2, 3, 2, 1, 0, 1}, {3, 2, 1, 2, 1, 2, 1, 0}};

static const float BIGPEN = 1e5f;

// Penalty term of one prediction step: id^2 + iq^2 > imax^2 ?
static inline float penalty(float id, float iq, float imax2) {
#pragma HLS INLINE
    return (id * id + iq * iq > imax2) ? BIGPEN : 0.0f;
}

static void solve_joint(const float xj[N_X], const float pj[N_PAR], const float w[N_W],
                        unsigned char prev, unsigned char &best_idx, float &best_cost) {
#pragma HLS INLINE
    const float is_d = xj[X_ID], is_q = xj[X_IQ];
    const float we = xj[X_WE], we_ref = xj[X_WREF];
    const float ct = xj[X_CT], st = xj[X_ST];

    const float aRd = pj[P_ARD], aRq = pj[P_ARQ], aW = pj[P_AW];
    const float bIq = pj[P_BIQ], dTL = pj[P_DTL];
    const float kVd = pj[P_KVD], kVq = pj[P_KVQ], imax2 = pj[P_IMAX2];

    const float kw12 = w[W_KW12], kw3 = w[W_KW3], kid = w[W_KID];
    const float ksw = w[W_KSW], id_ref = w[W_IDREF];

    // ---- dq voltage increments for the 8 states --------------------------
    float dVd[N_STATES], dVq[N_STATES];
VOLT:
    for (int n = 0; n < N_STATES; n++) {
#pragma HLS PIPELINE II = 1
        float vd_pu = ct * ALPHA_PU[n] + st * BETA_PU[n];
        float vq_pu = (-st) * ALPHA_PU[n] + ct * BETA_PU[n];
        dVd[n] = kVd * vd_pu;
        dVq[n] = kVq * vq_pu;
    }

    // ---- starting bound: previous state repeated three times ---------------
    const int p = prev;
    float id1 = aRd * is_d + dVd[p];
    float iq1 = aRq * is_q + dVq[p];
    float we1 = aW * we + bIq * iq1 - dTL;
    float ew = we_ref - we1, ei = id_ref - id1;
    float g_best = kw12 * ew * ew + kid * ei * ei;
    g_best = g_best + penalty(id1, iq1, imax2);

    float id2 = aRd * id1 + dVd[p];
    float iq2 = aRq * iq1 + dVq[p];
    float we2 = aW * we1 + bIq * iq2 - dTL;
    ew = we_ref - we2; ei = id_ref - id2;
    g_best = g_best + kw12 * ew * ew + kid * ei * ei;
    g_best = g_best + penalty(id2, iq2, imax2);

    float id3 = aRd * id2 + dVd[p];
    float iq3 = aRq * iq2 + dVq[p];
    float we3 = aW * we2 + bIq * iq3 - dTL;
    ew = we_ref - we3; ei = id_ref - id3;
    g_best = g_best + kw3 * ew * ew + kid * ei * ei;
    g_best = g_best + penalty(id3, iq3, imax2);

    int n1_best = prev;

    // ---- level 1: first state ------------------------------------------------
    float L1_id[N_STATES], L1_iq[N_STATES], L1_we[N_STATES], L1_c[N_STATES];
LEVEL1:
    for (int n1 = 0; n1 < N_STATES; n1++) {
#pragma HLS PIPELINE II = 1
        float a = aRd * is_d + dVd[n1];
        float b = aRq * is_q + dVq[n1];
        float c = aW * we + bIq * b - dTL;
        float e_w = we_ref - c, e_i = id_ref - a;
        float cost = kw12 * e_w * e_w + kid * e_i * e_i + ksw * SW[prev][n1];
        cost = cost + penalty(a, b, imax2);
        L1_id[n1] = a; L1_iq[n1] = b; L1_we[n1] = c; L1_c[n1] = cost;
    }

    // ---- level 2: first two states -------------------------------------------
    float L2_id[N_STATES * N_STATES], L2_iq[N_STATES * N_STATES];
    float L2_we[N_STATES * N_STATES], L2_c[N_STATES * N_STATES];
LEVEL2:
    for (int m = 0; m < N_STATES * N_STATES; m++) {
#pragma HLS PIPELINE II = 1
        const int n1 = m >> 3, n2 = m & 7;
        float a = aRd * L1_id[n1] + dVd[n2];
        float b = aRq * L1_iq[n1] + dVq[n2];
        float c = aW * L1_we[n1] + bIq * b - dTL;
        float e_w = we_ref - c, e_i = id_ref - a;
        float cost = L1_c[n1] + kw12 * e_w * e_w + kid * e_i * e_i + ksw * SW[n1][n2];
        cost = cost + penalty(a, b, imax2);
        L2_id[m] = a; L2_iq[m] = b; L2_we[m] = c; L2_c[m] = cost;
    }

    // ---- level 3: full sequences + running minimum (strict <, index order) ---
LEVEL3:
    for (int l = 0; l < N_STATES * N_STATES * N_STATES; l += 2) {
#pragma HLS PIPELINE II = 2
        const int m = l >> 3, n2 = m & 7, n1 = m >> 3;
        const float parent_d = aRd * L2_id[m];
        const float parent_q = aRq * L2_iq[m];
        const float parent_speed = aW * L2_we[m];
        float costs[2];
#pragma HLS ARRAY_PARTITION variable=costs complete
    CANDIDATES:
        for (int lane = 0; lane < 2; ++lane) {
#pragma HLS UNROLL
            const int n3 = (l & 7) + lane;
            const float a = parent_d + dVd[n3];
            const float b = parent_q + dVq[n3];
            const float c = parent_speed + bIq * b - dTL;
            const float e_w = we_ref - c, e_i = id_ref - a;
            float cost = L2_c[m] + kw3 * e_w * e_w + kid * e_i * e_i + ksw * SW[n2][n3];
            costs[lane] = cost + penalty(a, b, imax2);
        }
        // Both leaves have the same first action. Preserve strict ties and
        // ignore unordered candidates just as the scalar comparisons do.
        const bool take_first = costs[0] < g_best;
        const bool take_second = costs[1] < g_best;
        if (take_first || take_second) {
            g_best = take_second && (!take_first || costs[1] < costs[0]) ? costs[1] : costs[0];
            n1_best = n1;
        }
    }

    best_idx = (unsigned char)n1_best;
    best_cost = g_best;
}

struct JointJob {
    float input[N_X];
    float parameters[N_PAR];
    float weights[N_W];
    unsigned char previous;
    bool active;
};

static void load_job(JointJob& job, const float x[N_X], const float par[N_PAR],
                     const float weights[N_W], unsigned char previous)
{
#pragma HLS INLINE
#ifdef FCS_MPC_AXI_LITE_D8
    // The state and parameter windows have independent AXI-Lite memories.
    for (int i = 0; i < N_PAR; ++i) {
#pragma HLS PIPELINE II = 1
        if (i < N_X) {
            job.input[i] = x[i];
        }
        job.parameters[i] = par[i];
    }
#else
    for (int i = 0; i < N_X; ++i) {
        job.input[i] = x[i];
    }
    for (int i = 0; i < N_PAR; ++i) {
        job.parameters[i] = par[i];
    }
#endif
    for (int i = 0; i < N_W; ++i) {
#ifdef FCS_MPC_AXI_LITE_D8
#pragma HLS UNROLL
#endif
        job.weights[i] = weights[i];
    }
    job.previous = previous;
    job.active = true;
}

template<int Lane>
static void run_job(JointJob job, unsigned char& index, float& cost)
{
#pragma HLS INLINE off
    index = 0;
    cost = 0.0f;
    if (job.active) {
        solve_joint(job.input, job.parameters, job.weights, job.previous, index, cost);
    }
}

#if defined(FCS_MPC_AXI_LITE_REPLICATED) || defined(FCS_MPC_AXI_LITE_D8)
constexpr int QUAD_LANES = 4;

static void run_quad(JointJob first, JointJob second, JointJob third, JointJob fourth,
                     unsigned char& first_index, unsigned char& second_index,
                     unsigned char& third_index, unsigned char& fourth_index,
                     float& first_cost, float& second_cost, float& third_cost, float& fourth_cost)
{
#pragma HLS INLINE off
#pragma HLS DATAFLOW
    run_job<0>(first, first_index, first_cost);
    run_job<1>(second, second_index, second_cost);
    run_job<2>(third, third_index, third_cost);
    run_job<3>(fourth, fourth_index, fourth_cost);
}
#elif !defined(FCS_MPC_AXI_LITE_SHARED)
static void run_pair(JointJob first, JointJob second, unsigned char& first_index,
                     unsigned char& second_index, float& first_cost, float& second_cost)
{
#pragma HLS INLINE off
#pragma HLS DATAFLOW
    run_job<0>(first, first_index, first_cost);
    run_job<1>(second, second_index, second_cost);
}
#endif

static unsigned char initial_state(unsigned char index)
{
    return index >= 1 && index <= N_STATES ? index - 1 : 0;
}

void fcs_mpc(const float x[MAX_JOINTS][N_X],
             const float par[MAX_JOINTS][N_PAR],
             const float w[N_W],
             const unsigned char prev_init[MAX_JOINTS],
             unsigned char idx_out[MAX_JOINTS],
             float cost_out[MAX_JOINTS],
             int n_joints,
             int reset) {
#pragma HLS INTERFACE mode = s_axilite port = x bundle = CTRL
#pragma HLS INTERFACE mode = s_axilite port = par bundle = CTRL
#pragma HLS INTERFACE mode = s_axilite port = w bundle = CTRL
#pragma HLS INTERFACE mode = s_axilite port = prev_init bundle = CTRL
#pragma HLS INTERFACE mode = s_axilite port = idx_out bundle = CTRL
#pragma HLS INTERFACE mode = s_axilite port = cost_out bundle = CTRL
#pragma HLS INTERFACE mode = s_axilite port = n_joints bundle = CTRL
#pragma HLS INTERFACE mode = s_axilite port = reset bundle = CTRL
#pragma HLS INTERFACE mode = s_axilite port = return bundle = CTRL

    // Per-joint state kept between calls: last applied state, 0-based.
    static unsigned char prev_state[MAX_JOINTS] = {};
    if (n_joints < 1 || n_joints > MAX_JOINTS) {
        return;
    }

    float wl[N_W];
#ifdef FCS_MPC_AXI_LITE_D8
#pragma HLS ARRAY_PARTITION variable=wl complete
#endif
COPY_W:
    for (int i = 0; i < N_W; i++) wl[i] = w[i];

#if defined(FCS_MPC_AXI_LITE_REPLICATED) || defined(FCS_MPC_AXI_LITE_D8)
#ifdef FCS_MPC_AXI_LITE_D8
JOINT_GROUPS:
    for (int base = 0; base < n_joints; base += QUAD_LANES) {
#pragma HLS LOOP_TRIPCOUNT min=1 max=2
#pragma HLS PIPELINE off
#else
    constexpr int base = 0;
#endif
#ifdef FCS_MPC_AXI_LITE_D8
    JointJob jobs[QUAD_LANES];
#else
    JointJob jobs[QUAD_LANES] = {};
#endif
    unsigned char indices[QUAD_LANES];
    float costs[QUAD_LANES];
#pragma HLS ARRAY_PARTITION variable=jobs complete
#pragma HLS ARRAY_PARTITION variable=indices complete
#pragma HLS ARRAY_PARTITION variable=costs complete
LOAD_JOINTS:
    for (int lane = 0; lane < QUAD_LANES; ++lane) {
        const int j = base + lane;
        if (j < n_joints) {
            load_job(jobs[lane], x[j], par[j], wl, reset ? initial_state(prev_init[j]) : prev_state[j]);
#ifdef FCS_MPC_AXI_LITE_D8
        } else {
            jobs[lane] = JointJob{};
#endif
        }
    }

    run_quad(jobs[0], jobs[1], jobs[2], jobs[3],
             indices[0], indices[1], indices[2], indices[3],
             costs[0], costs[1], costs[2], costs[3]);

STORE_JOINTS:
    for (int lane = 0; lane < QUAD_LANES; ++lane) {
        const int j = base + lane;
        if (j < n_joints) {
            prev_state[j] = indices[lane];
            idx_out[j] = indices[lane] + 1;
            cost_out[j] = costs[lane];
        }
    }
#ifdef FCS_MPC_AXI_LITE_D8
    }
#endif
#elif defined(FCS_MPC_AXI_LITE_SHARED)
JOINTS:
    for (int j = 0; j < n_joints; ++j) {
#pragma HLS LOOP_TRIPCOUNT min=1 max=4
#pragma HLS PIPELINE off
        JointJob job = {};
        load_job(job, x[j], par[j], wl, reset ? initial_state(prev_init[j]) : prev_state[j]);

        unsigned char index;
        float cost;
        run_job<0>(job, index, cost);
        prev_state[j] = index;
        idx_out[j] = index + 1;
        cost_out[j] = cost;
    }
#else
JOINTS:
    for (int j = 0; j < n_joints; j += 2) {
#pragma HLS LOOP_TRIPCOUNT min=1 max=2
#pragma HLS PIPELINE off
        JointJob first = {}, second = {};
        const int next = j + 1;
        const bool has_second = next < n_joints;
        load_job(first, x[j], par[j], wl, reset ? initial_state(prev_init[j]) : prev_state[j]);
        if (has_second) {
            load_job(second, x[next], par[next], wl,
                     reset ? initial_state(prev_init[next]) : prev_state[next]);
        }

        unsigned char first_index, second_index;
        float first_cost, second_cost;
        run_pair(first, second, first_index, second_index, first_cost, second_cost);
        prev_state[j] = first_index;
        idx_out[j] = first_index + 1;
        cost_out[j] = first_cost;
        if (has_second) {
            prev_state[next] = second_index;
            idx_out[next] = second_index + 1;
            cost_out[next] = second_cost;
        }
    }
#endif
}
