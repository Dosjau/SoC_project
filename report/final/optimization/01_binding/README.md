# D8 floating-point operator mapping on Arty Z7-20

Mapping floating-point addition to FPGA logic freed 72 of the baseline’s 140 DSP slices. Both implementations met the 31.25 µs deadline on every measured eight-joint step. D8-fabric had 44 ns of margin on its slowest observed step.

| Variant | Routed DSP | Routed LUT | Setup slack at 100 MHz | Median full step | Slowest full step | Steps within deadline |
|---|---:|---:|---:|---:|---:|---:|
| D8-baseline | 140 | 38,206 | +0.587 ns | 30.591 µs | 30.742 µs | 320/320 |
| D8-fabric | 68 | 41,728 | +0.361 ns | 31.052 µs | 31.206 µs | 320/320 |

D8-fabric used 3,522 additional LUTs. Its slowest measured full step took 0.465 µs longer than the baseline’s. Both used the same design for eight joints and the same benchmark. The full step includes AXI-Lite input writes, kernel execution and output reads. It excludes the motor-model update. In each build, all 2,560 joint decisions matched the reference in both switching index and binary32 cost. A separate check also matched all 2,560 retained indices.

Vivado stopped D8-maxDSP at placement. At the common post-optimization stage the three designs used 140 DSP and 41,573 LUT (baseline), 228 DSP and 35,257 LUT (maxDSP), and 68 DSP and 43,729 LUT (fabric). The device has 220 DSP slices. D8-maxDSP therefore has no routed design or board latency measurement. [Vivado DRC report](D8-maxDSP/fcs_arty_d8_wrapper_drc_opted.rpt)

The measurements support selecting D8-fabric when saving DSP slices takes priority. D8-baseline retains a larger observed timing margin. The 320-step replay tests the recorded input windows and does not establish a worst-case bound for other workloads.

[Method and reproduction instructions](method.md) · [Comparison CSV](comparison.csv) · [Baseline samples](D8-baseline/board/samples.csv) · [Fabric samples](D8-fabric/board/samples.csv)
