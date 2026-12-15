# Two-candidate LEVEL3 on Arty Z7-20

The original D8-fabric remains the better implementation on this device. The two-candidate pipeline shortened the eight-joint HLS schedule from 1,972 to 1,460 cycles, but exceeded the XC7Z020 LUT budget. Sharing arithmetic over two cycles per pair produced a working bitstream with the original 1,972-cycle schedule and 3,826 more routed LUTs.

| Implementation | LEVEL3 iterations × initiation interval | LEVEL3 latency (HLS cycles) | DSP | LUT | Resource report |
|---|---:|---:|---:|---:|---|
| Original D8-fabric | 512 × 1 | 582 | 68 | 41,728 | Routed |
| Two candidates, one pair per cycle | 256 × 1 | 326 | 124 | 63,880 | After optimization, before placement |
| Two candidates, one pair every two cycles | 256 × 2 | 582 | 68 | 45,554 | Routed |

Vivado stopped the one-pair-per-cycle design at placement with DRC UTLZ-1. The target has 53,200 LUTs. No hardware time was recorded for this variant. The original and compact designs met setup and hold at 100 MHz.

## Physical measurements

| Variant | START to DONE, median / max (µs) | Full step, median / max (µs) | Within 31.25 µs |
|---|---:|---:|---:|
| Original D8-fabric, rerun | 19.751 / 19.778 | 31.148 / 31.231 | 320/320 |
| Two candidates, one pair every two cycles | 19.751 / 19.791 | 31.148 / 31.225 | 320/320 |

Both variants ran on the same board in the same standalone session with the same ELF, input data, 100 MHz PL clock, and 325 MHz ARM timer. The full step includes all AXI-Lite input writes, kernel execution and output reads. START to DONE is the shorter interval observed by the processor. Each run used one warm-up pass followed by five timed passes over 64 eight-joint frames from eight distinct Maxon windows. Medians were identical to the timer tick. The full-step maxima differed by only two timer ticks.

For each bitstream, the audit confirmed 2,560 exact switching-index and binary32 cost pairs, and 2,560 retained indices. A frame-by-frame cross-check also compared all captured cost words and indices between builds. Both new C++ schedules passed the full C simulation with zero index or cost mismatches across 76,808 decisions.

## C++ change and reproduction

[LEVEL3 source](hls/axi_lite/fcs_mpc.cpp) · [Patch against the original](level3.patch) · [Reference project revision](https://github.com/Dosjau/SoC_project/tree/042c9be92cb40c9c05cab52c6919c42e680ea797)

Each iteration evaluates adjacent leaves with the same first action and second-level parent. The two candidates share the parent products and retain the original arithmetic order. Strict comparisons preserve the incumbent on ties and ignore an unordered candidate. The four joint-processing lanes, eight slots, AXI-Lite register map, and D8-fabric floating-point bindings are unchanged.

Run `python build.py REPO SHORT_NEW_BUILD_DIRECTORY` for one pair per cycle. Add `--compact` for one pair every two cycles. Use Vitis HLS and Vivado 2022.1 with the Arty Z7-20 board files. The exact compiled sources are archived in the variant directories. The capture tool and original mixed benchmark ELF are included. Run `python compare.py reference/board pair-ii2/board` from this folder to compare the hardware samples.

[Comparison CSV](comparison.csv) · [Reference raw measurements](reference/board/samples.csv) · [Compact raw measurements](pair-ii2/board/samples.csv) · [Hardware audit](pair-ii2/board/audit.log) · [Vivado capacity failure](pair-ii1/fcs_arty_d8_wrapper_drc_opted.rpt)
