#include "../hls/fcs_mpc.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

bool check(const char* label, FcsMpcInput input, FcsMpcParams params,
           bool reset, int expected)
{
    const int actual = fcs_mpc(input, params, reset);
    if (actual != expected) {
        std::cerr << "FAIL " << label << ": expected index " << expected
                  << ", got " << actual << '\n';
        return false;
    }

    std::cout << "PASS " << label << ": index " << actual << '\n';
    return true;
}

bool replay(const char* path, FcsMpcParams params)
{
    std::ifstream trace(path);
    if (!trace) {
        std::cerr << "Cannot open replay file " << path << '\n';
        return false;
    }

    std::size_t samples = 0;
    std::size_t mismatches = 0;
    std::string line;
    while (std::getline(trace, line)) {
        std::istringstream row(line);
        unsigned long long step;
        FcsMpcInput input;
        int expected;
        if (!(row >> step >> input.id >> input.iq >> input.we >> input.we_ref >>
              input.ct >> input.st >> expected) || expected < 1 || expected > 8 ||
            !(row >> std::ws).eof() || !std::isfinite(input.id) ||
            !std::isfinite(input.iq) || !std::isfinite(input.we) ||
            !std::isfinite(input.we_ref) || !std::isfinite(input.ct) ||
            !std::isfinite(input.st)) {
            std::cerr << path << ": invalid replay row " << samples + 1 << '\n';
            return false;
        }

        const int actual = fcs_mpc(input, params, samples == 0);
        if (actual != expected) {
            if (mismatches == 0) {
                std::cerr << "First replay mismatch at k=" << step
                          << ": expected index " << expected << ", got " << actual << '\n';
            }
            ++mismatches;
        }
        ++samples;
    }
    if (!trace.eof() || samples == 0) {
        std::cerr << "Empty or unreadable replay file " << path << '\n';
        return false;
    }
    std::cout << "Replay " << path << ": " << mismatches << " mismatches / "
              << samples << " samples\n";
    return mismatches == 0;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc > 2) {
        std::cerr << "Usage: " << argv[0] << " [replay.txt]\n";
        return 1;
    }
    const float ts = 1.0f / 32000.0f;
    const float resistance = 0.5f;
    const float inductance = 0.45e-3f;
    const float pole_pairs = 7.0f;
    const float torque_constant = 1.5f * pole_pairs * 0.008667f;
    const float inertia = 4.4e-6f;
    const float voltage = 48.0f;
    const float a_r = 1.0f - ts * resistance / inductance;
    const float b_iq = ts * pole_pairs * torque_constant / inertia;
    const float voltage_scale = ts * voltage / inductance;
    const FcsMpcParams nominal = {
        a_r, a_r, 1.0f, b_iq, 0.0f, voltage_scale, voltage_scale
    };
    FcsMpcParams zero_voltage = nominal;
    zero_voltage.vd_scale = 0.0f;
    zero_voltage.vq_scale = 0.0f;

    // At ct = 0, st = -1, the 100 and 011 states act purely on q.
    const FcsMpcInput stopped = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f};
    FcsMpcInput positive = stopped;
    positive.we_ref = 100.0f;
    FcsMpcInput negative = stopped;
    negative.we_ref = -100.0f;

    int failures = 0;
    failures += !check("reset at rest", stopped, nominal, true, 1);
    failures += !check("positive speed demand", positive, nominal, false, 2);
    failures += !check("retain 100 on exact tie", stopped, zero_voltage, false, 2);
    failures += !check("negative speed demand", negative, nominal, false, 5);
    failures += !check("retain 011 on exact tie", stopped, zero_voltage, false, 5);
    failures += !check("reset clears previous index", stopped, zero_voltage, true, 1);
    failures += !check("reset sample is processed", positive, nominal, true, 2);

    // Holding iq at exactly 20 A is feasible. A positive voltage would reduce
    // speed error but push iq over the limit and incur the current penalty.
    FcsMpcParams no_current_decay = nominal;
    no_current_decay.a_rq = 1.0f;
    no_current_decay.b_iq = 1.0f;
    FcsMpcInput at_current_limit = stopped;
    at_current_limit.iq = 20.0f;
    at_current_limit.we_ref = 80.0f;
    failures += !check("penalize current above 20 A", at_current_limit, no_current_decay, true, 1);

    if (argc == 2 && failures == 0) {
        failures += !replay(argv[1], nominal);
    }
    return failures == 0 ? 0 : 1;
}
