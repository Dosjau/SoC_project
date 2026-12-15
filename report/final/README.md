# FCS-MPC Accelerator for Multi-Motor Control

ECE4810J · Group 4 · Fall 2026 · Arty Z7-20

[Full report (PDF)](Group_4_FCS_MPC_report.pdf) · [Editable report (Word)](Group_4_FCS_MPC_report.docx) · [Figures and project evidence (ZIP)](Group_4_figures_and_evidence.zip) · [D8 optimization](optimization/)

Four parallel search units processed eight joints in two batches. The original D8 mixed-input replay completed all 320 steps within 31.25 µs, with a maximum of 30.680 µs. The interval includes AXI-Lite transfers, computation and readback. A closed-loop plant update remains outside this measurement.

| Report pages | Topic | Supporting files |
|---|---|---|
| 1–7 | Motor model, predictive control, ARM results and single-joint pipelining | [C model](../../arm/motor.c), [trace](../../traces/maxon_repeat.csv), [early HLS reports](../../results/hls/single_joint/) |
| 8–12 | AXI-Lite, RTL and board verification | [XSim waveform](../../results/arty_z7_20/d/rtl_waveform/), [B/C/D sweep](../../results/arty_z7_20/benchmark/sweep/), [D8 mixed inputs](../../results/arty_z7_20/d8/mixed/) |
| 13–17 | Deadline and single-call capacity | [1–32 joints](../../results/arty_z7_20/benchmark/scaling/arty/), [capacity and Linux measurements](../../results/arty_z7_20/capacity/) |
| 18–25 | D8 operator mapping and paired candidate scoring | [Methods, bitstreams, captures and figures](optimization/) |
| 26–28 | Conclusions, C++ appendix, references and contributions | [LEVEL3 patch](optimization/02_level3/level3.patch) |

The 5,461-slot design used a separate bitstream and host. Its median full call took 20.323 **ms**. Eight is the largest demonstrated joint count within one 31.25 **µs** period on bare-metal D8.

[SHA-256 checksums](SHA256SUMS.txt) cover all eight downloadable documents and archives in this folder and its optimization subfolder.
