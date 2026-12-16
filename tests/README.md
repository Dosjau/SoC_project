# Verification layers

| File | Purpose |
|---|---|
| [tb_fcs_mpc.cpp](tb_fcs_mpc.cpp) | Single-joint reset, positive and negative demand, ties, current-threshold tests and optional golden replay |
| [tb_fcs_mpc_multi4.cpp](tb_fcs_mpc_multi4.cpp) | Four mixed inputs, history retention and permutation. Set `FCS_MPC_MULTI_TOP=fcs_mpc_multi4_hybrid` for hybrid scheduling. |
| [tb_fcs_mpc_axi_lite.cpp](tb_fcs_mpc_axi_lite.cpp) | AXI-Lite C interface, odd active count, state isolation, exact cost bits and index for each replay row and slot |
| [test_pynq_replay.py](test_pynq_replay.py) | Host tests with simulated MMIO. No FPGA required. |
| [csim_single_joint.tcl](csim_single_joint.tcl), [csim_axi_lite.tcl](csim_axi_lite.tcl) | Select sources, compile flags, test arguments and top for each family |
| [multi4_directives.tcl](multi4_directives.tcl), [axi_lite_directives.tcl](axi_lite_directives.tcl) | Select medium-DSP multiplication and the export library for the chosen IP |

From the root, run `python3 -B scripts/verify_submission.py` for native compilation and the capture audits. For Vitis C simulation, synthesis and RTL co-simulation see [BUILD.md](../docs/BUILD.md). The single-joint replay expects the vector file without cost. The AXI-Lite replay expects the extra cost column and uses `-ffp-contract=off` to preserve arithmetic order.

A duplicate input in all slots can conceal wiring errors. The board [mixed-vector tests](../results/arty_z7_20/benchmark/mixed/) and [eight-slot replay](../results/arty_z7_20/d8/mixed/) vary the starting offset per joint. The history probe leaves reset low and the weights zero. All tested candidates tie, so their indices should retain each slot's last winner.
