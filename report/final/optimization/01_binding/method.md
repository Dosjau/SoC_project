# D8 arithmetic on the Arty Z7-20

All three designs use four floating-point search lanes to process eight independent joints in two groups. They use the same search order, weights, AXI-Lite register interface, FPGA part (XC7Z020-1), clock constraint (10 ns) and Vivado implementation settings. The arithmetic bindings are the experimental variable.

| Design | HLS floating-point multiplication | HLS floating-point addition |
|---|---|---|
| D8-maxDSP | `config_op fmul -impl maxdsp` | Default |
| D8-baseline | `config_op fmul -impl meddsp` | Default |
| D8-fabric | `config_op fmul -impl meddsp` | `config_op fadd -impl fabric` |

The fabric directive applies to the HLS `fadd` operation. Other operators can use DSPs. The design still uses binary32. An earlier synthesis trial bound only the final-stage d-axis prediction addition to fabric. It generated a fabric adder but the HLS estimate stayed at 140 DSPs. The reported D8-fabric experiment uses the whole `fadd` operator class. Each design folder contains its actual HLS script, the C-simulation result, the HLS synthesis report, the generated operator names and its IP package.

## Physical measurements

1. Shut down the PYNQ Linux image and stop at U-Boot on the dedicated Arty. Use the D8 PS initialization and Xilinx standalone BSP to prepare the ARM for the bare-metal OCM benchmark. Archive the same eight-slot mixed test ELF hash in each board measurement.
2. Verify the base register map and clocks for the benchmark: the accelerator at 0x40000000, PL at 100 MHz and ARM global timer at 325 MHz. The boot preparation and capture scripts check the OCM layout, CPU and timer configuration. XSDB programs the bitstream before the timed runs and restores the borrowed OCM bytes afterward.
3. Use eight windows from `maxon_repeat.csv` beginning at rows 0, 1000, 2500, 4500, 6000, 6500, 7500 and 8000. Each window contains 64 consecutive samples. Make one warm-up pass followed by five measured passes. That gives 320 timed eight-joint frames and 2,560 joint decisions per bitstream.
4. Time the entire accelerator round trip. Start before checking idle and writing the 48 new inputs and reset control. Stop after reading all eight indices and costs. Reference checks, diagnostic calls and transfers over JTAG run outside this interval. The CSV also records the shorter interval from issuing START until observing DONE.
5. Match every switching index and all 32 bits of every cost against Maxon. After each frame perform a separate zero-weight, no-reset call to verify retained indices. Independently audit the decoded CSV and count deadline misses from integer timer ticks. At 325 MHz, 10,156 ticks pass and 10,157 ticks exceed 31.25 microseconds.

## Evidence

Compare LUT and DSP counts at the same Vivado stage. The post-optimization (before placement) reports cover all designs that reached `opt_design`. The post-route reports and measured timing cover implemented bitstreams. HLS latency estimates are in FPGA cycles and exclude ARM transfers. Post-route setup and hold slack and the measured full-step deadline are independent criteria.

The acceptance rule for D8-fabric is fewer than 140 routed DSPs, setup and hold closure at 100 MHz, all Maxon indices and costs exact, and all 320 full steps at or below 31.25 microseconds.

## Sources and reproduction

[Project revision used for the experiment](https://github.com/Dosjau/SoC_project/tree/042c9be92cb40c9c05cab52c6919c42e680ea797) · [D8 benchmark, vector generator, capture, and audit](https://github.com/Dosjau/SoC_project/tree/042c9be92cb40c9c05cab52c6919c42e680ea797/results/arty_z7_20/benchmark).

Run `python build.py REPO SHORT_EMPTY_BUILD_DIRECTORY` with Vitis HLS and Vivado 2022.1 installed. The script runs full-trace C simulation, exports each IP, and attempts implementation for each design. It reports an unsuccessful overall run if any requested design fails. To build one design at a time use `--variants baseline`, `--variants maxDSP`, or `--variants fabric`. For a successful design, the `overlay` directory contains the bitstream, HWH and post-route reports.

For board reproduction, follow the linked “D8 with eight independent inputs” procedure to build the mixed benchmark ELF. On the prepared dedicated board run `python capture.py REPO BIT ELF FRESH_WORK_DIR FRESH_RESULT_DIR --serial BOARD_SERIAL --name D8-fabric`. Use the same ELF for every measured design. The included CSVs contain the integer ticks, eight cost words, two packed index words, and two packed retained-index words for every frame.
