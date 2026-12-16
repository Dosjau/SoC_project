# FCS-MPC Accelerator for Multi-Motor Control

This report is the pre-feedback snapshot. The later [standalone closed-loop results](../../results/pynq_z1/closed_loop_d8/) include the plant update on the ARM processor. Dayana's revised report is a separate course deliverable. See the [combined project guide](../../README.md) for all contributions.

ECE4810J · Group 4 · Fall 2026 · Arty Z7-20

[Archived PDF](https://github.com/Dosjau/SoC_project/blob/f8f8b4ee12763efc4181b6138d6910f6724caf5e/report/final/Group_4_FCS_MPC_report.pdf) · [Archived Word file](https://github.com/Dosjau/SoC_project/blob/f8f8b4ee12763efc4181b6138d6910f6724caf5e/report/final/Group_4_FCS_MPC_report.docx) · [Original evidence bundle](https://github.com/Dosjau/SoC_project/blob/f8f8b4ee12763efc4181b6138d6910f6724caf5e/report/final/Group_4_figures_and_evidence.zip) · [D8 optimization](optimization/)

Four parallel search units processed eight joints in two batches. The original D8 mixed-input replay completed all 320 steps within 31.25 µs, with a maximum of 30.680 µs. The interval includes AXI-Lite transfers, computation and readback. A closed-loop plant update remains outside this measurement.

| Report pages | Topic | Supporting files |
|---|---|---|
| 1–7 | Motor model, predictive control, ARM results and single-joint pipelining | [C model](../../arm/motor.c), [trace](../../traces/maxon_repeat.csv), [early HLS reports](../../results/hls/single_joint/) |
| 8–12 | AXI-Lite, RTL and board verification | [XSim waveform](../../results/arty_z7_20/d/rtl_waveform/), [B/C/D sweep](../../results/arty_z7_20/benchmark/sweep/), [D8 mixed inputs](../../results/arty_z7_20/d8/mixed/) |
| 13–17 | Deadline and single-call capacity | [1–32 joints](../../results/arty_z7_20/benchmark/scaling/arty/), [capacity and Linux measurements](../../results/arty_z7_20/capacity/) |
| 18–25 | D8 operator mapping and paired candidate scoring | [Methods, bitstreams, captures and figures](optimization/) |
| 26–28 | Conclusions, C++ appendix, references and contributions | [LEVEL3 patch](optimization/02_level3/level3.patch) |

The 5,461-slot design used a separate bitstream and host. Its median full call took 20.323 **ms**. Eight is the largest demonstrated joint count within one 31.25 **µs** period on bare-metal D8.

[Original report checksums](https://github.com/Dosjau/SoC_project/blob/f8f8b4ee12763efc4181b6138d6910f6724caf5e/report/final/SHA256SUMS.txt) cover the eight documents and archives in the original snapshot. The code ZIP has a separate checksum manifest at its root.
