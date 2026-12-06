# Eight-joint D8 hybrid on Arty Z7-20

D8 reuses four parallel search datapaths for two consecutive groups of
four joints. The PL ran at 100 MHz. The Cortex-A9 global timer ran at
325 MHz. Vitis HLS reported a maximum scheduled latency of 1,918 PL
cycles after pipelining the state and parameter loads.

The board replayed Maxon rows `k=0..127` across eight active slots, with
one warm-up and three measured replays. All 3,072 measured switching
indices and binary32 cost values matched the reference.

| Metric | Samples | Median (us) | P95 (us) | Maximum (us) | Over 31.25 us |
|---|---:|---:|---:|---:|---:|
| START to DONE | 384 | 19.229 | 19.240 | 19.240 | 0 |
| Full step | 384 | 30.632 | 30.646 | 30.649 | 0 |

The full step included the idle check, all 48 input writes, reset/start
writes, waiting for DONE and reading both index words and all eight costs.
Parameters and weights were loaded before the timed replays. The worst
observed step completed with 0.601 us of margin against the 31.25 us period.

After routing, Vivado reported +0.587 ns setup slack, +0.017 ns hold slack,
38,206 LUTs and 140 DSPs.

- [Measured CSV](D8.csv) and [JTAG capture log](D8_capture.log)
- [Vivado timing](timing_routed.rpt) and [utilization](utilization_routed.rpt)
- [HLS synthesis](fcs_mpc_csynth.rpt) and [C/RTL co-simulation](fcs_mpc_cosim.rpt)
- [Register map](xfcs_mpc_hw.h) and [packaged D8 IP](xilinx_com_axi_lite_d8_fcs_mpc_1_0.zip)
- [Reproduction steps](../benchmark/REPRODUCE.md#eight-joint-hybrid-d8)
- [FCS-MPC source](../../../hls/axi_lite/fcs_mpc.cpp) and [ARM benchmark source](../benchmark/benchmark.c)

The [mixed-input verification](mixed/README.md) includes the measured latency
and per-slot state checks with eight distinct Maxon windows.
