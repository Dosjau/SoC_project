# Build, validation and packaging tools

Use [the build guide](../docs/BUILD.md) for command lines. Launch PowerShell wrappers from the repository root. They stage the selected sources under a fresh work directory.

| Script | Inputs and output |
|---|---|
| [check_trace.py](check_trace.py) | Checks time order, continuity, finite values and gate mapping. Optionally emits testbench input. |
| [verify_submission.py](verify_submission.py) | Checks the PYNQ serial summary, host tests, original D8 capture, four optimization captures, and native controller replays. |
| [run_single_joint_csim.ps1](run_single_joint_csim.ps1) | Selects direct or AXI-Lite sources, architecture, replay length, work root and HLS stage. |
| [run_hls.tcl](run_hls.tcl) | Loads the configuration via `SOC_HLS_CONFIG`, sets device and clock and runs C simulation, synthesis, XSim or IP export as requested. |
| [build_d_capacity.ps1](build_d_capacity.ps1), [build_d_capacity.tcl](build_d_capacity.tcl) | Stage and synthesize the D8 derivative for the requested slot count. |
| [build_d_capacity_arty.ps1](build_d_capacity_arty.ps1) | Builds the Arty design with the exported IP and board files, optionally stopping after synthesis. |
| [d_capacity_board.py](d_capacity_board.py), [verify_d_capacity.tcl](verify_d_capacity.tcl) | Prepare data, exercise the extended buffers over XSDB and audit returned indices, costs and saved state. |
| [package_submission.py](package_submission.py) | Creates the [code submission](../submission/) from tracked files at a Git revision and verifies the included checksums. |

The board-specific capture and synthesis scripts live alongside their data in [the Arty benchmark](../results/arty_z7_20/benchmark/), [capacity tests](../results/arty_z7_20/capacity/), [PYNQ](../pynq/) and [optimization experiments](../report/final/optimization/).
