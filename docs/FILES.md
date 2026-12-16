# File guide for Group 4

The code ZIP preserves the repository paths below. The package root includes `INVENTORY.tsv` with one row per included Git file, byte count and SHA-256 digest. The following tables map each part of the project to its purpose and entry points. Names repeated across builds have the same meaning unless a local README states otherwise.

## Start with the experiment

| Goal | Start here | Required inputs |
|---|---|---|
| Inspect model parameters and simulated controller | [Simulink_model](../Simulink_model/) | MATLAB, Simulink, Simscape Electrical |
| Understand the voltage conversion and plant integration | [arm](../arm/) | `motor.c`, `motor.h` and an inverter command |
| Reproduce the original ARM baseline | [arm/arch_a_test](../arm/arch_a_test/) | ARM Linux, `build_sweep.sh`, `bench_a.cpp` and `golden_replay.txt` |
| Check the controller on a workstation | [tests](../tests/), [traces](../traces/) | [verify_submission.py](../scripts/verify_submission.py) |
| Select and synthesize the IP | [hls](../hls/), [scripts](../scripts/) | C++ kernel, testbench, HLS configuration, directives |
| Measure simulated feedback | [Linux harness](../pynq/closed_loop_d8/), [standalone board application](../results/pynq_z1/closed_loop_d8/) | Matched D8 design, ARM plant and selected software environment |
| Review the original timing and optimizations | [Results guide](../results/), [optimization](../report/final/optimization/) | HLS and Vivado reports, CSV captures and logs |

The [project Makefile](../Makefile) builds the early motor example from [main.c](../main.c). It does not build the FPGA. Refer to [BUILD.md](BUILD.md) for the HLS and implementation flow.

## Arty Z7-20 files

Paths here are relative to [results/arty_z7_20](../results/arty_z7_20/).

| Path or filename | Purpose |
|---|---|
| `b/`, `c/`, `d/`, `d8/` | Post-route area and timing by build. The D8 folder also contains its packaged IP, driver map and capture. The B and C IP packages are in [results/ip](../results/ip/). Regenerate D with the four-slot export command. |
| `d/rtl_waveform/` | The WDB database, WCFG display settings, VCD signals, Tcl trace script, transaction report and XSim screenshot explain the D four-joint latency. |
| `benchmark/build_arty.tcl` | Connects the PS, AXI interconnect, reset logic and selected controller. Produces bitstream, HWH and routed reports. |
| `benchmark/benchmark.c`, `start.S`, `ocm.ld` | Bare-metal measurement program, startup code and linker layout. The [complete procedure](../results/arty_z7_20/benchmark/REPRODUCE.md) includes the ARM build and board sequence. |
| `generate_vectors.py`, `mixed_joint_vectors.py`, `verify_mixed.tcl` | Generate common and independent windows. The Tcl driver exercises the four-slot interface. The mixed-vector script checks history and exact results. |
| `capture.tcl`, `decode_capture.py`, `compare_latency.py` | Load the ELF and bitstream, retrieve the binary capture, decode timer words and check outcomes. |
| `benchmark/B.csv`, `C.csv`, `D.csv` | Initial benchmark. Use `benchmark/sweep/` for all twelve active-count cases, `benchmark/mixed/` for four histories and `d8/mixed/` for eight. |
| `benchmark/scaling/` | `prepare.ps1` stages sources. `scale.py` generates vectors and decodes results. `scale.cpp` runs paired measurements. `save_vfp.S` handles floating-point state. `run_arm.sh` and `run_pynq.py` support separate host paths. |
| `benchmark/scaling/arty/` | Two 1–32 captures, per-step samples and per-size summaries. `capacity/` under this path checks invalid counts on fixed D8 using `generate_capacity_vectors.py` and `verify_capacity.tcl`. |
| `capacity/` | The separate enlarged-buffer build. HLS reports, block RAM allocation, implementation logs, route reports and DRC evidence cover the size boundary. The delivered BIT, HWH and register header are in `build/arty_z7_20/dcap5461/`. |
| `capacity/board_5461/` | XSDB capture, register map, raw returned words and exact comparison of two complete frames and a third state probe. |
| `capacity/arm/` | `build.py` builds `arm_capacity.cpp` with the solver in `kernel/`. `run_arm_capacity.sh` launches the ARM binary against `fixtures/`. Fixture binaries contain parameters, weights, seeds, inputs and expected joint results. |
| `capacity/matched_scaling/` | `prepare.py` stages the Linux run, `run_linux.py` loads hardware, `capture.c` measures calls and `capture.tcl` supports XSDB capture. `compare.py` pairs data with `arm_results.zip`. `deadline_gap.py` checks intermediate sizes and `plot.py` draws the comparison. |

## Optimization files

The dedicated [optimization folder](../report/final/optimization/) keeps the experimental builds separate from the shared kernel.

| File group | Purpose |
|---|---|
| `01_binding/` | `build.py` stages original, maximum-DSP and fabric variants. `collect.py` summarizes builds. `method.md` explains controls. The variant folders hold HLS settings, operator lists and implementation reports. |
| `02_level3/` | `hls/axi_lite` holds paired C++ sources. `level3.patch` shows the change. `build.py` and `hls.tcl` produce the two schedules. `summary.py` collects results. `compare.py` checks corresponding decisions and timing in the baseline rerun and compact build. |
| Both experiments | `capture.py` is the board harness. The Tcl files prepare or restore the test environment. Read the local methods before running any board script. `comparison.csv` summarizes variants. `board/` holds the 320-frame samples, metadata and audit logs for each successful capture. |
| `graphs.py`, `maps.py` and `figures/` | Replot archived data and physical cell locations. The source TSV exports are in `D8_figures_and_evidence.zip`. Follow the [plot instructions](../report/final/optimization/README.md#reproduce-the-analysis). |
| `D8_Arty_DSP_experiment.zip` and `D8_LEVEL3_pair_Arty.zip` | Original build bundles with the benchmark ELF, implemented hardware files and logs. A failed implementation has no bitstream. |

## Reading the hardware files

- `.xsa` packages a Vitis hardware platform. The standalone PYNQ-Z1 XSA includes the generated driver and bitstream. `.bit` programs the fabric. `.hwh` identifies IP instances and addresses for software.
- `xfcs_mpc_hw.h` records the generated register addresses. Use the header from the same configuration as the hardware.
- `.rpt`, `.log` and `serial_output.txt` preserve tool or board output. `.csv` files are either raw samples or summaries, as identified by the local README. `.bin` files include raw captures and fixtures and must retain their original byte order.
- `.gitattributes` and `.gitignore` control checkout formatting and generated output. The packaging script reads Git objects directly to preserve source bytes and Linux line endings.
