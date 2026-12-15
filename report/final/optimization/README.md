# D8 optimization on the Arty Z7-20

[Optimization report (PDF)](D8_FPGA_optimization.pdf) · [Editable report (Word)](D8_FPGA_optimization.docx) · [Figures and evidence (ZIP)](D8_figures_and_evidence.zip) · [Full project report](../)

## What changed

| Session and build | DSP | LUT | Maximum full step | Deadline passes |
|---|---:|---:|---:|---:|
| 1 · D8-baseline | 140 | 38,206 | 30.742 µs | 320/320 |
| 1 · D8-fabric | 68 | 41,728 | 31.206 µs | 320/320 |
| 2 · D8-fabric control | 68 | 41,728 | 31.231 µs | 320/320 |
| 2 · Paired LEVEL3, II = 2 | 68 | 45,554 | 31.225 µs | 320/320 |

Each row covers one warm-up followed by five timed passes of 64 frames, with eight independent joint windows. Every measured run matched 2,560 switching indices and binary32 cost words and passed 2,560 retained-index checks. The host timer includes communication and accelerator execution. It excludes the separate diagnostic call and motor model.

## Experiment 1. Operator mapping

[Complete experiment with HLS IPs, implemented bitstreams and benchmark ELF](D8_Arty_DSP_experiment.zip) · [Method](01_binding/method.md) · [Comparison CSV](01_binding/comparison.csv) · [Source and reports](01_binding/)

Mapping floating-point addition to logic freed 72 DSP slices and consumed 3,522 more LUTs. The multiplier-heavy variant required 228 of the 220 available DSP slices and failed before placement.

![Register density and DSP locations in Vivado rebuilds of the baseline and fabric designs](figures/06_placement.png)

## Experiment 2. Two candidate endings per iteration

[Complete experiment with compact bitstream and benchmark ELF](D8_LEVEL3_pair_Arty.zip) · [C++ patch](02_level3/level3.patch) · [Comparison CSV](02_level3/comparison.csv) · [Source and reports](02_level3/)

At initiation interval 1, the paired loop reduced the HLS estimate for eight joints from 1,972 to 1,460 cycles, but required 63,880 of 53,200 LUTs. Only the compact paired implementation at interval 2 reached the board. Its median full step matched the control at 31.148 µs.

![Measured full-step latency of the compact loop and the D8-fabric control](figures/13_second.png)

## Reproduce the analysis

The numbered directories contain the text reports, scripts and raw captures for browsing. Extract the corresponding complete archive into a separate directory for the original hardware files. The reported builds used Vivado and Vitis HLS 2022.1. The repository's default controller remains unchanged.

Run the following from this folder with Python, Matplotlib and NumPy. The first command compares the original paired board captures. The plotting scripts write to the ignored regenerated directory. For the physical placement plot, extract only the 03_map_rebuild directory from D8_figures_and_evidence.zip into this folder first.

```sh
python 02_level3/compare.py 02_level3/reference/board 02_level3/pair-ii2/board
python graphs.py
python maps.py
```

[All 14 figures](figures/) · [Original eight-joint benchmark](../../../results/arty_z7_20/benchmark/) · [Full report and checksums](../)
