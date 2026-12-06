// ***Made with claude***
// bench_a.cpp -- architecture A timing: fcs_mpc() on the ARM for N = 1..MAX_JOINTS.
// Test harness only (not core code). Build against a copy of hls/axi_lite with a larger
// MAX_JOINTS, see build_sweep.sh. Usage: ./bench_a golden_replay.txt [out.csv]
#include "fcs_mpc.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static double now_us() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec * 1e-3;
}

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: %s golden_replay.txt [out.csv]\n", argv[0]); return 2; }
    const char* out_path = argc > 2 ? argv[2] : "arch_a_timing.csv";

    // Same parameters and weights as tests/tb_fcs_mpc_axi_lite.cpp.
    const float ts = 1.0f / 32000.0f, ts_l = ts / 0.00045f, a_r = 1.0f - ts_l * 0.5f;
    const float kt = 1.5f * 7.0f * 0.008667f, b_iq = ts * 7.0f * kt / 0.0000044f;
    const float vscale = ts_l * 48.0f, kw12 = 1.0f / (0.8f * 0.8f);
    const float w[N_W] = {kw12, 3.0f * kw12, 5.0f, 0.0f, 0.0f};
    const float nominal[N_PAR] = {a_r, a_r, 1.0f, b_iq, 0.0f, vscale, vscale, 400.0f};

    // Load real controller inputs from the replay file (k id iq we we_ref ct st idx cost).
    std::vector<std::vector<float>> rows;
    std::ifstream f(argv[1]);
    std::string line;
    while (std::getline(f, line) && rows.size() < 1000) {
        std::istringstream s(line);
        float k, v[N_X], idx, cost;
        if (s >> k >> v[X_ID] >> v[X_IQ] >> v[X_WE] >> v[X_WREF] >> v[X_CT] >> v[X_ST] >> idx >> cost)
            rows.emplace_back(v, v + N_X);
    }
    if (rows.empty()) { std::fprintf(stderr, "no rows read from %s\n", argv[1]); return 1; }

    static float x[MAX_JOINTS][N_X], par[MAX_JOINTS][N_PAR], cost_out[MAX_JOINTS];
    static unsigned char prev_init[MAX_JOINTS], idx_out[MAX_JOINTS];
    for (int j = 0; j < MAX_JOINTS; ++j) { std::memcpy(par[j], nominal, sizeof nominal); prev_init[j] = 1; }

    FILE* out = std::fopen(out_path, "w");
    std::fprintf(out, "n_joints,median_us_per_call,us_per_joint\n");
    const int calls = 2000, trials = 7;
    unsigned sink = 0;

    for (int n = 1; n <= MAX_JOINTS; ++n) {
        std::vector<double> t;
        for (int trial = 0; trial < trials; ++trial) {
            // Each joint gets a different trace row, so joints don't all see the same input.
            for (int j = 0; j < n; ++j)
                std::memcpy(x[j], rows[(j * 37) % rows.size()].data(), sizeof x[j]);
            fcs_mpc(x, par, w, prev_init, idx_out, cost_out, n, 1);  // reset + warm-up
            double t0 = now_us();
            for (int c = 0; c < calls; ++c) {
                for (int j = 0; j < n; ++j)  // advance each joint through the trace
                    std::memcpy(x[j], rows[(j * 37 + c) % rows.size()].data(), sizeof x[j]);
                fcs_mpc(x, par, w, prev_init, idx_out, cost_out, n, 0);
                sink += idx_out[0];
            }
            t.push_back((now_us() - t0) / calls);
        }
        std::sort(t.begin(), t.end());
        double med = t[trials / 2];
        std::fprintf(out, "%d,%.3f,%.3f\n", n, med, med / n);
        std::printf("N=%2d  %9.3f us/call  %7.3f us/joint\n", n, med, med / n);
    }
    std::fclose(out);
    std::fprintf(stderr, "(checksum %u)\n", sink);  // keeps the calls from being optimized away
    return 0;
}
