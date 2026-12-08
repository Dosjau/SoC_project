#include "fcs_mpc.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <time.h>
#include <vector>

namespace {
constexpr int capacity = 5461;
constexpr std::int64_t deadline_ns = 31250;
static_assert(MAX_JOINTS == capacity, "Build with the staged CPU capacity header");
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559, "binary32 required");
float inputs[2][capacity][N_X], parameters[capacity][N_PAR], weights[N_W];
unsigned char seeds[(capacity + 3) / 4 * 4], indices[capacity], expected_indices[2][capacity];
float costs[capacity];
std::uint32_t expected_costs[2][capacity];

template<typename Buffer>
void load(const std::string& path, Buffer& buffer) {
    std::ifstream in(path, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(&buffer), sizeof(buffer)) || in.peek() != EOF)
        throw std::runtime_error("Missing or wrong length: " + path);
}

void load_fixture(const std::string& dir) {
    const std::uint32_t one = 1;
    if (*reinterpret_cast<const unsigned char*>(&one) != 1)
        throw std::runtime_error("The fixture requires a little-endian host");
    load(dir + "/params.bin", parameters);
    load(dir + "/weights.bin", weights);
    load(dir + "/seeds.bin", seeds);
    for (int f = 0; f < 2; ++f) {
        const auto suffix = "_" + std::to_string(f) + ".bin";
        load(dir + "/inputs" + suffix, inputs[f]);
        load(dir + "/expected_index" + suffix, expected_indices[f]);
        load(dir + "/expected_cost" + suffix, expected_costs[f]);
    }
}

std::int64_t time_ns() {
    timespec t;
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &t) != 0)
        throw std::runtime_error(std::strerror(errno));
    return std::int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}

std::int64_t run_frame(int n, int frame) {
    std::fill_n(indices, n, 0xff);
    std::fill_n(costs, n, std::numeric_limits<float>::quiet_NaN());
    const auto start = time_ns();
    fcs_mpc(inputs[frame], parameters, weights, seeds, indices, costs, n, frame == 0);
    const auto duration = time_ns() - start;
    for (int j = 0; j < n; ++j) {
        std::uint32_t bits;
        std::memcpy(&bits, &costs[j], sizeof(bits));
        if (indices[j] != expected_indices[frame][j] || bits != expected_costs[frame][j]) {
            std::cerr << "Mismatch at n=" << n << " frame=" << frame << " joint=" << j
                      << " index=" << unsigned(indices[j]) << " expected=" << unsigned(expected_indices[frame][j])
                      << " cost_bits=0x" << std::hex << bits << " expected=0x" << expected_costs[frame][j]
                      << std::dec << '\n';
            throw std::runtime_error("Fixture verification failed");
        }
    }
    return duration;
}

int parse_positive(const std::string& value, int limit) {
    if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos)
        throw std::runtime_error("Expected a positive integer: " + value);
    const long result = std::stol(value);
    if (result < 1 || result > limit) throw std::runtime_error("Value out of range: " + value);
    return static_cast<int>(result);
}

std::vector<int> sizes(const std::string& selection) {
    if (selection == "all") {
        std::vector<int> values;
        for (int n = 1; n <= capacity; ++n) values.push_back(n);
        return values;
    }
    std::vector<int> values;
    std::size_t begin = 0;
    while (true) {
        const auto end = selection.find(',', begin);
        int n = parse_positive(selection.substr(begin, end - begin), capacity);
        if (std::find(values.begin(), values.end(), n) != values.end())
            throw std::runtime_error("Duplicate joint count: " + std::to_string(n));
        values.push_back(n);
        if (end == std::string::npos) break;
        begin = end + 1;
    }
    return values;
}
}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 3 || argc > 5)
            throw std::runtime_error("Usage: arm_capacity FIXTURES OUTPUT [REPEATS [N1,N2,...|all]]");
        load_fixture(argv[1]);
        const int repeats = argc >= 4 ? parse_positive(argv[3], 100000) : 10;
        const auto counts = sizes(argc >= 5 ? argv[4] : "1,2,4,8,9,16,32,64,128,256,512,1024,2048,4096,5460,5461");
        std::ofstream raw(std::string(argv[2]) + "/raw.csv");
        std::ofstream summary(std::string(argv[2]) + "/summary.csv");
        raw.exceptions(std::ios::badbit | std::ios::failbit);
        summary.exceptions(std::ios::badbit | std::ios::failbit);
        raw << "joints,repeat,frame,reset,elapsed_ns,deadline_met\n";
        summary << "joints,calls,min_us,median_us,p95_us,max_us,deadline_misses\n" << std::fixed << std::setprecision(4);
        for (int n : counts) {
            run_frame(n, 0);
            run_frame(n, 1);
            std::vector<std::int64_t> samples;
            samples.reserve(2 * repeats);
            for (int r = 1; r <= repeats; ++r) {
                for (int f = 0; f < 2; ++f) {
                    const auto ns = run_frame(n, f);
                    samples.push_back(ns);
                    raw << n << ',' << r << ',' << f << ',' << (f == 0) << ',' << ns << ',' << (ns <= deadline_ns) << '\n';
                }
            }
            std::sort(samples.begin(), samples.end());
            const auto misses = samples.end() - std::upper_bound(samples.begin(), samples.end(), deadline_ns);
            const auto median_us = (samples[repeats - 1] / 1000.0 + samples[repeats] / 1000.0) / 2;
            const auto p95 = (95 * samples.size() + 99) / 100 - 1;
            summary << n << ',' << samples.size() << ',' << samples.front() / 1000.0 << ','
                    << median_us << ',' << samples[p95] / 1000.0 << ',' << samples.back() / 1000.0 << ',' << misses << '\n';
            raw.flush();
            summary.flush();
            std::cout << "PASS n=" << n << " calls=" << samples.size() << " deadline_misses=" << misses << '\n';
        }
        raw.close();
        summary.close();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
