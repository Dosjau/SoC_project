# Results and measurement boundaries

## Reading the evidence

| Question | Where to look | What is measured |
|---|---|---|
| Was the C++ decision correct? | [Single-joint logs](hls/single_joint/), [AXI-Lite C simulation](hls/axi_lite_dual/) | Trace and directed checks |
| How long does the logic run? | [D waveform](arty_z7_20/d/rtl_waveform/) | 1,943 cycles from internal START to DONE. The corresponding AXI testbench transaction took 2,804 cycles. |
| What fits on the device? | [Arty routed reports](arty_z7_20/) | Occupied LUT, FF, DSP and BRAM, setup and hold slack |
| Which architecture meets 32 kHz? | [1–4 sweep](arty_z7_20/benchmark/sweep/latency_sweep.md) | At four active slots, maximum round trips were 15.511 µs for B, 43.200 µs for C and 25.735 µs for D |
| Are slot histories independent? | [B/C/D mixed tests](arty_z7_20/benchmark/mixed/mixed_joint_report.md), [D8 mixed tests](arty_z7_20/d8/mixed/) | Separate input windows, bitwise cost checks and zero-weight history probes |
| How does D8 scale? | [1–32 paired tests](arty_z7_20/benchmark/scaling/arty/) | Two host launches at nine joints. All 96 nine-joint steps missed the period. |
| What sets one-launch capacity? | [Implementation limit](arty_z7_20/capacity/), [matched Linux timings](arty_z7_20/capacity/matched_scaling/) | 5,461 slots fit. 5,462 crossed a buffer boundary and exceeded LUT capacity. |
| Can D8 use fewer DSPs? | [Binding and LEVEL3](../report/final/optimization/) | Four 320-frame hardware runs, two over-capacity designs, placement maps and timing |
| How expensive is feedback? | [PYNQ-Z1 standalone](pynq_z1/closed_loop_d8/) | Host state preparation through index readback, followed by motor simulation |

## PYNQ-Z1 feedback results

Each configuration used 10,000 sequential updates, with the first 200 excluded from timing. The load changed at step 5,000. The five-joint full loop never exceeded 29.55 µs. At eight joints, the maximum command delay was 31.13 µs and the maximum including the plant was 35.65 µs. All 9,800 eight-joint full loops missed. The simulation still advanced by the nominal sample period each time.

[Serial output](pynq_z1/closed_loop_d8/serial_output.txt) is the original board record. [Timing CSV](pynq_z1/closed_loop_d8/timing.csv) transcribes the aggregate values at their printed precision. The submission check compares all eight rows against the log. This record supplies no per-step latency samples or golden costs. The independent replay results establish numerical agreement on the recorded trace.

The [Linux feedback harness](../pynq/closed_loop_d8/) has a different load, current threshold, cost function and motor integration rate. The [large-buffer Linux experiment](arty_z7_20/capacity/matched_scaling/) also passed at five joints, using a distinct host and workload. Do not transfer either result to D8-fabric without measuring that exact configuration.

## Resource reports

`*_csynth.rpt` reports HLS estimates. `*_cosim.rpt` records RTL co-simulation. Use `utilization_routed.rpt` and `timing_routed.rpt` for implemented device area and timing. For a failed build, consult the post-optimization utilization and DRC logs. A failed placement provides no board timing.
