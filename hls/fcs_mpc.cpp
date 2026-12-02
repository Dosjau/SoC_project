#include "fcs_mpc.h"

namespace mpc {

constexpr int state_count = 8;
constexpr int sequence_count = state_count * state_count * state_count;
constexpr float speed_weight = 1.5625f;
constexpr float terminal_speed_weight = 4.6875f;
constexpr float current_weight = 5.0f;
constexpr float current_limit_squared = 400.0f;
constexpr float current_penalty = 100000.0f;

struct VoltageVector {
    float alpha;
    float beta;
};

// Specification v1 order: 000, 100, 110, 010, 011, 001, 101, 111.
constexpr VoltageVector vectors[state_count] = {
    {0.0f, 0.0f},
    {2.0f / 3.0f, 0.0f},
    {1.0f / 3.0f, 0.5773502692f},
    {-1.0f / 3.0f, 0.5773502692f},
    {-2.0f / 3.0f, 0.0f},
    {-1.0f / 3.0f, -0.5773502692f},
    {1.0f / 3.0f, -0.5773502692f},
    {0.0f, 0.0f},
};

struct VoltageIncrement {
    float d;
    float q;
};

struct Prediction {
    float id;
    float iq;
    float we;
};

Prediction predict(Prediction state, VoltageIncrement voltage, FcsMpcParams params)
{
    const float id = params.a_rd * state.id + voltage.d;
    const float iq = params.a_rq * state.iq + voltage.q;
    const float we = params.a_w * state.we + params.b_iq * iq - params.d_tl;
    return {id, iq, we};
}

float add_stage_cost(float cost, Prediction state, float we_ref, float weight)
{
    const float speed_error = we_ref - state.we;
    cost = cost + weight * speed_error * speed_error + current_weight * state.id * state.id;
    if (state.id * state.id + state.iq * state.iq > current_limit_squared) {
        cost += current_penalty;
    }
    return cost;
}

int select_state(FcsMpcInput input, FcsMpcParams params, int previous_state)
{
#pragma HLS INLINE
    VoltageIncrement voltages[state_count];
#pragma HLS ARRAY_PARTITION variable=voltages complete
    for (int state = 0; state < state_count; ++state) {
#pragma HLS PIPELINE II=1
        const VoltageVector vector = vectors[state];
        const float vd = input.ct * vector.alpha + input.st * vector.beta;
        const float vq = -input.st * vector.alpha + input.ct * vector.beta;
        voltages[state] = {params.vd_scale * vd, params.vq_scale * vq};
    }

    const Prediction measured = {input.id, input.iq, input.we};
    int best_state = previous_state;
    float best_cost = 0.0f;
    // The first iteration seeds the minimum with the repeated previous state.
    // The other iterations visit all 512 sequences in table order.
    for (int candidate = 0; candidate <= sequence_count; ++candidate) {
#pragma HLS PIPELINE II=1
        const bool seed = candidate == 0;
        const unsigned sequence = static_cast<unsigned>(candidate - 1);
        const int first = seed ? previous_state : sequence / (state_count * state_count);
        const int second = seed ? previous_state : (sequence / state_count) % state_count;
        const int third = seed ? previous_state : sequence % state_count;

        const Prediction step1 = predict(measured, voltages[first], params);
        const float cost1 = add_stage_cost(0.0f, step1, input.we_ref, speed_weight);
        const Prediction step2 = predict(step1, voltages[second], params);
        const float cost2 = add_stage_cost(cost1, step2, input.we_ref, speed_weight);
        const Prediction step3 = predict(step2, voltages[third], params);
        const float cost3 = add_stage_cost(cost2, step3, input.we_ref, terminal_speed_weight);
        if (seed || cost3 < best_cost) {
            best_cost = cost3;
            best_state = first;
        }
    }

    return best_state;
}

struct JointJob {
    FcsMpcInput input;
    FcsMpcParams params;
    int previous;
};

template<int Lane>
void select_lane(JointJob job, int& next)
{
#pragma HLS INLINE off
    next = select_state(job.input, job.params, job.previous);
}

void select_pair(JointJob first, JointJob second, int& next_first, int& next_second)
{
#pragma HLS INLINE off
#pragma HLS DATAFLOW
    select_lane<0>(first, next_first);
    select_lane<1>(second, next_second);
}

}  // namespace mpc

int fcs_mpc(FcsMpcInput input, FcsMpcParams params, bool reset)
{
    static int previous_state = 0;
    previous_state = mpc::select_state(input, params, reset ? 0 : previous_state);
    return previous_state + 1;
}

void fcs_mpc_multi4(const FcsMpcInput inputs[fcs_mpc_joint_count],
                    const FcsMpcParams params[fcs_mpc_joint_count],
                    bool reset, int indices[fcs_mpc_joint_count])
{
    static int previous_states[fcs_mpc_joint_count] = {};
#pragma HLS ARRAY_PARTITION variable=previous_states complete
    // Keep the joint loop sequential so all four slots share one datapath.
    for (int joint = 0; joint < fcs_mpc_joint_count; ++joint) {
#pragma HLS PIPELINE off
        const int previous = reset ? 0 : previous_states[joint];
        const int selected = mpc::select_state(inputs[joint], params[joint], previous);
        previous_states[joint] = selected;
        indices[joint] = selected + 1;
    }
}

void fcs_mpc_multi4_hybrid(const FcsMpcInput inputs[fcs_mpc_joint_count],
                          const FcsMpcParams params[fcs_mpc_joint_count],
                          bool reset, int indices[fcs_mpc_joint_count])
{
#pragma HLS INTERFACE mode=ap_memory port=inputs storage_type=ram_1p
#pragma HLS INTERFACE mode=ap_memory port=params storage_type=ram_1p
#pragma HLS INTERFACE mode=ap_memory port=indices storage_type=ram_1p
    static int previous_states[fcs_mpc_joint_count] = {};
#pragma HLS ARRAY_PARTITION variable=previous_states complete
    // Load each pair through the same memory ports used by the shared core.
    for (int first = 0; first < fcs_mpc_joint_count; first += 2) {
#pragma HLS PIPELINE off
        const int second = first + 1;
        const mpc::JointJob first_job = {inputs[first], params[first], reset ? 0 : previous_states[first]};
        const mpc::JointJob second_job = {inputs[second], params[second], reset ? 0 : previous_states[second]};
        int next_first, next_second;
        mpc::select_pair(first_job, second_job, next_first, next_second);
        previous_states[first] = next_first;
        previous_states[second] = next_second;
        indices[first] = next_first + 1;
        indices[second] = next_second + 1;
    }
}
