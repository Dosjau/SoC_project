# Arty Z7-20 scaling results

The D8 accelerator met the 31.25 µs period at 1–8 active joints across two
independent captures. At eight joints, the slowest measured accelerator
round trip was 30.674 µs, leaving 0.576 µs. At 9–32 joints, every accelerator
step missed the period. Nine joints were the first count requiring two
host calls to D8.

The FPGA round trip was faster than the single-core Cortex-A9 kernel in
all 3,072 paired measurements. The speedup based on the median at each
joint count ranged from 6.00× to 18.00×. The Cortex-A9 kernel exceeded
31.25 µs in all observed steps, starting at one joint.

| Joints | Arty ARM kernel median (µs) | D8 round-trip median (µs) | D8 round-trip max (µs) | D8 misses | Paired speedup | Even's prior Linux ARM median (µs) |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 69.249 | 11.535 | 11.557 | 0/96 | 6.00× | 72.497 |
| 4 | 275.806 | 15.729 | 15.757 | 0/96 | 17.53× | 288.474 |
| 5 | 344.963 | 26.468 | 26.492 | 0/96 | 13.03× | 360.835 |
| 8 | 551.489 | 30.646 | 30.674 | 0/96 | 18.00× | 577.257 |
| 9 | 620.649 | 43.148 | 43.209 | 96/96 | 14.38× | 649.575 |
| 16 | 1102.880 | 62.517 | 62.545 | 96/96 | 17.64× | 1154.685 |
| 24 | 1654.246 | 93.702 | 93.732 | 96/96 | 17.65× | 1732.046 |
| 32 | 2205.612 | 124.895 | 124.948 | 96/96 | 17.66× | 2311.497 |

Even's [published Architecture A measurements](https://github.com/Dosjau/SoC_project/blob/3eec5066308595fe4ce55bd60e2ba2c01513094a/arm/arch_a_test/arch_a_timing.csv)
came from a separate Linux run with its own timing protocol. The paired
speedup uses only the bare-metal data from the same Arty board. The round
trip median for eight joints was 18.84× faster than Even's earlier Linux
median. The matched-fixture Linux benchmark can provide a separate baseline.

## Measurement and validation

Both captures used D8 at 100 MHz and the Cortex-A9 global timer at
325 MHz. Each capture used one warm-up pass and six timed passes of
eight Maxon frames for each joint count. Each active joint received its
own trace window. The benchmark checked 50,688 timed switching indices
and exact binary32 costs per implementation across the two captures.

The ARM interval covers the `fcs_mpc()` call with inputs staged in RAM.
The FPGA round trip includes the idle check, AXI-Lite input writes,
START/DONE polling and output reads. For more than eight joints it also
includes the handoff of the previous switching indices between host
calls, with groups of up to eight. The motor-model update belongs to a
closed-loop timing test.

See the [build and capture procedure](../README.md). Decode each capture
at 325 MHz and combine its timing rows by joint count. The comparison
uses the median and maximum of all 96 rows per count. Count a deadline
miss when the full-step time exceeds 31.25 µs.

## Captures

- [Combined summary](summary_combined.csv) and [all 3,072 samples](samples_combined.csv)
- First capture [raw binary](results.bin), [XSDB log](capture.log), [samples](samples.csv) and [summary](summary.csv)
- Confirmation capture [raw binary](results_confirm.bin), [XSDB log](capture_confirm.log), [samples](samples_confirm.csv) and [summary](summary_confirm.csv)

The Maxon fixture is identical to the one in the
[ARM-only benchmark](https://github.com/Dosjau/SoC_project/blob/042c9be92cb40c9c05cab52c6919c42e680ea797/results/arty_z7_20/benchmark/scaling/Even_ARM_scaling_1-32.zip).
The SHA-256 digests identify the exact inputs used for both captures.

| File | SHA-256 |
|---|---|
| `scale_vectors.inc` | `70ce8f4b470f728d44e8592ba714c0c2f79e45c42456331ea5db504bb3f337d3` |
| `fcs_arty_d8.bit` | `b323285cb7955b7ae59c7d8c015fe9b99a0ed2d81504d44af8fa8a53a392117b` |
| `benchmark.elf` | `896eab3f243258df32f63a4b4bb4c31ef85168328375970a36f48c69e79fefbe` |
