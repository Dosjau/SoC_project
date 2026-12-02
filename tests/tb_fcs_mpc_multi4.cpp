#include "../hls/fcs_mpc.h"

#include <iostream>

#ifndef FCS_MPC_MULTI_TOP
#define FCS_MPC_MULTI_TOP fcs_mpc_multi4
#endif

namespace {

bool check(const char* label, const FcsMpcInput (&inputs)[fcs_mpc_joint_count],
           const FcsMpcParams (&params)[fcs_mpc_joint_count], bool reset,
           const int (&expected)[fcs_mpc_joint_count])
{
    int actual[fcs_mpc_joint_count] = {};
    FCS_MPC_MULTI_TOP(inputs, params, reset, actual);
    for (int joint = 0; joint < fcs_mpc_joint_count; ++joint) {
        if (actual[joint] != expected[joint]) {
            std::cerr << "FAIL " << label << ", slot " << joint << ": expected "
                      << expected[joint] << ", got " << actual[joint] << '\n';
            return false;
        }
    }
    std::cout << "PASS " << label << '\n';
    return true;
}

}  // namespace

int main()
{
    const FcsMpcParams nominal = {0.9652778f, 0.9652778f, 1.0f, 4.5243217f,
                                  0.0f, 3.3333333f, 3.3333333f};
    FcsMpcParams limited_params = nominal;
    limited_params.a_rq = 1.0f;
    limited_params.b_iq = 1.0f;
    FcsMpcParams zero_voltage = nominal;
    zero_voltage.vd_scale = 0.0f;
    zero_voltage.vq_scale = 0.0f;

    const FcsMpcInput forward = {0.0f, 0.0f, 0.0f, 100.0f, 0.0f, -1.0f};
    const FcsMpcInput reverse = {0.0f, 0.0f, 0.0f, -100.0f, 0.0f, -1.0f};
    const FcsMpcInput limited = {0.0f, 20.0f, 0.0f, 80.0f, 0.0f, -1.0f};
    const FcsMpcInput stopped = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f};
    const FcsMpcInput mixed[] = {forward, reverse, limited, forward};
    const FcsMpcParams mixed_params[] = {nominal, nominal, limited_params, zero_voltage};
    const FcsMpcInput permuted[] = {limited, forward, forward, reverse};
    const FcsMpcParams permuted_params[] = {limited_params, zero_voltage, nominal, nominal};
    const FcsMpcInput tied[] = {stopped, stopped, stopped, stopped};
    const FcsMpcParams tied_params[] = {zero_voltage, zero_voltage, zero_voltage, zero_voltage};
    const int mixed_expected[] = {2, 5, 1, 1};
    const int permuted_expected[] = {1, 1, 2, 5};
    const int reset_expected[] = {1, 1, 1, 1};

    int failures = 0;
    failures += !check("four mixed samples and parameter sets", mixed, mixed_params, true, mixed_expected);
    failures += !check("keep each slot's previous index on a tie", tied, tied_params, false, mixed_expected);
    failures += !check("reset and permute samples and parameters", permuted, permuted_params, true, permuted_expected);
    failures += !check("retain each permuted slot", tied, tied_params, false, permuted_expected);
    failures += !check("reset all four slots", tied, tied_params, true, reset_expected);
    return failures == 0 ? 0 : 1;
}
