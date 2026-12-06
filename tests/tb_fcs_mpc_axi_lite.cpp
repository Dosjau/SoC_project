#include "../hls/axi_lite/fcs_mpc.h"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

bool check_state()
{
    const float x[MAX_JOINTS][N_X] = {};
    const float par[MAX_JOINTS][N_PAR] = {};
    const float weights[N_W] = {};
    unsigned char initial[MAX_JOINTS];
    unsigned char next_initial[MAX_JOINTS];
    for (int slot = 0; slot < MAX_JOINTS; ++slot) {
        initial[slot] = 1 + (slot + 1) % N_STATES;
        next_initial[slot] = 1 + (slot + 2) % N_STATES;
    }
    unsigned char indices[MAX_JOINTS] = {};
    float costs[MAX_JOINTS] = {};

    fcs_mpc(x, par, weights, initial, indices, costs, MAX_JOINTS, 1);
    for (int joint = 0; joint < MAX_JOINTS; ++joint) {
        if (indices[joint] != initial[joint] || costs[joint] != 0.0f) {
            std::cerr << "FAIL independent reset at slot " << joint << '\n';
            return false;
        }
    }

    constexpr int partial_batch = MAX_JOINTS - 1;
    fcs_mpc(x, par, weights, next_initial, indices, costs, partial_batch, 1);
    for (int joint = 0; joint < MAX_JOINTS; ++joint) {
        const unsigned char expected = joint < partial_batch ? next_initial[joint] : initial[joint];
        if (indices[joint] != expected || costs[joint] != 0.0f) {
            std::cerr << "FAIL partial reset at slot " << joint << '\n';
            return false;
        }
    }
    fcs_mpc(x, par, weights, initial, indices, costs, MAX_JOINTS, 0);
    for (int joint = 0; joint < MAX_JOINTS; ++joint) {
        const unsigned char expected = joint < partial_batch ? next_initial[joint] : initial[joint];
        if (indices[joint] != expected || costs[joint] != 0.0f) {
            std::cerr << "FAIL persistent state at slot " << joint << '\n';
            return false;
        }
    }
    std::cout << "PASS AXI-Lite reset, odd joint count and slot isolation\n";
    return true;
}

bool replay(const char* path, int limit)
{
    const float ts = 1.0f / 32000.0f;
    const float ts_l = ts / 0.00045f;
    const float a_r = 1.0f - ts_l * 0.5f;
    const float kt = 1.5f * 7.0f * 0.008667f;
    const float b_iq = ts * 7.0f * kt / 0.0000044f;
    const float vscale = ts_l * 48.0f;
    const float speed_scale = 0.8f;
    const float kw12 = 1.0f / (speed_scale * speed_scale);
    const float weights[N_W] = {kw12, 3.0f * kw12, 5.0f, 0.0f, 0.0f};
    const float nominal[N_PAR] = {a_r, a_r, 1.0f, b_iq, 0.0f, vscale, vscale, 400.0f};
    float params[MAX_JOINTS][N_PAR];
    for (auto& par : params) {
        std::memcpy(par, nominal, sizeof nominal);
    }

    std::ifstream trace(path);
    float input[MAX_JOINTS][N_X] = {};
    unsigned char initial[MAX_JOINTS];
    for (auto& index : initial) {
        index = 1;
    }
    unsigned char indices[MAX_JOINTS] = {};
    float costs[MAX_JOINTS] = {};
    int rows = 0, index_mismatches = 0, cost_mismatches = 0;
    std::string line;
    while ((limit == 0 || rows < limit) && std::getline(trace, line)) {
        std::istringstream row(line);
        int k, expected_index;
        float expected_cost;
        if (!(row >> k >> input[0][X_ID] >> input[0][X_IQ] >> input[0][X_WE]
                  >> input[0][X_WREF] >> input[0][X_CT] >> input[0][X_ST]
                  >> expected_index >> expected_cost) || !(row >> std::ws).eof()) {
            std::cerr << "Malformed replay at row " << rows + 1 << '\n';
            return false;
        }
        for (int joint = 1; joint < MAX_JOINTS; ++joint) {
            std::memcpy(input[joint], input[0], sizeof input[0]);
        }
        fcs_mpc(input, params, weights, initial, indices, costs, MAX_JOINTS, rows == 0);
        for (int joint = 0; joint < MAX_JOINTS; ++joint) {
            if (indices[joint] != expected_index && ++index_mismatches == 1) {
                std::cerr << "First index mismatch at k=" << k << ", slot " << joint << '\n';
            }
            if (std::memcmp(&costs[joint], &expected_cost, sizeof(float)) != 0 &&
                ++cost_mismatches == 1) {
                std::cerr << "First cost mismatch at k=" << k << ", slot " << joint << '\n';
            }
        }
        ++rows;
    }
    if (rows == 0 || (limit != 0 ? rows != limit : !trace.eof())) {
        std::cerr << "Replay is empty, unreadable or shorter than requested\n";
        return false;
    }
    std::cout << "Golden replay: " << rows << " rows, " << rows * MAX_JOINTS
              << " decisions, " << index_mismatches << " index mismatches, "
              << cost_mismatches << " bitwise cost mismatches\n";
    return index_mismatches == 0 && cost_mismatches == 0;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc > 3) {
        return 2;
    }
    const int limit = argc == 3 ? std::atoi(argv[2]) : 0;
    return check_state() && (argc < 2 || replay(argv[1], limit)) ? 0 : 1;
}
