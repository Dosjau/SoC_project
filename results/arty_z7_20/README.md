# Arty Z7-20 reports

The Vivado reports come from the routed Arty Z7-20 designs at 100 MHz.
The Vitis HLS reports record synthesis estimates and C/RTL co-simulation.
B, C and D use the same AXI-Lite register map.

| Architecture | Vivado timing | Vivado utilization | HLS synthesis | C/RTL co-simulation | Register map |
|---|---|---|---|---|---|
| B | [Timing](b/timing_routed.rpt) | [Utilization](b/utilization_routed.rpt) | [Synthesis](b/hls/fcs_mpc_csynth.rpt) | [Co-simulation](b/hls/fcs_mpc_cosim.rpt) | [AXI-Lite](b/hls/xfcs_mpc_hw.h) |
| C | [Timing](c/timing_routed.rpt) | [Utilization](c/utilization_routed.rpt) | [Synthesis](c/hls/fcs_mpc_csynth.rpt) | [Co-simulation](c/hls/fcs_mpc_cosim.rpt) | [AXI-Lite](c/hls/xfcs_mpc_hw.h) |
| D | [Timing](d/timing_routed.rpt) | [Utilization](d/utilization_routed.rpt) | [Synthesis](../hls/axi_lite_dual/fcs_mpc_csynth.rpt) | [Co-simulation](../hls/axi_lite_dual/fcs_mpc_cosim.rpt) | [AXI-Lite](../hls/axi_lite_dual/xfcs_mpc_hw.h) |

See the [one-to-four joint sweep and ARM comparison](benchmark/sweep/latency_sweep.md),
the [original four-joint run](benchmark/latency_comparison.md) and the
[measurement procedure](benchmark/REPRODUCE.md).

The [mixed-input verification](benchmark/mixed/mixed_joint_report.md)
checks golden outputs and independent switching history in all four slots.

The [eight-joint D8 prototype](d8/README.md) includes its packaged IP,
register map, HLS and Vivado reports, and physical board measurements.
