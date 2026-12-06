# Arty Z7-20 sweep with one to four active joints

The same ARM executable measured all twelve configurations on one Arty Z7-20.
The PL ran at 100 MHz and the Cortex-A9 global timer at 325 MHz. For each configuration,
the benchmark replayed Maxon rows `k=0..127` once as warm-up and five times for measurement.
Each active joint received the same trace. All 19,200 measured joint outputs matched the
golden switching indices and binary32 cost bits.

B and D met the 31.25 us full-step period on all 640 measured steps at every joint count.
C met it at one and two joints and exceeded it on all 640 steps at both three and four joints.

## ARM comparison

Even timed `fcs_mpc()` compiled for the ARM processor, with inputs from
[Maxon](../../../../traces/maxon_repeat.csv) and parameters from
[the AXI-Lite testbench](../../../../tests/tb_fcs_mpc_axi_lite.cpp). He reported
approximately 72 us per active joint with near-linear scaling. The ARM column
uses that slope to estimate one call at each joint count. The ratios divide
the ARM estimate by the measured median full step on Arty, which includes
writing inputs, starting the accelerator, waiting for DONE and reading the outputs.

| Active joints | ARM estimate (us) | B median (us) | C median (us) | D median (us) | Estimated ARM/B | Estimated ARM/C | Estimated ARM/D |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | ~72 | 11.489 | 11.489 | 11.489 | 6.27x | 6.27x | 6.27x |
| 2 | ~144 | 12.791 | 22.018 | 13.185 | 11.26x | 6.54x | 10.92x |
| 3 | ~216 | 14.123 | 32.578 | 23.938 | 15.29x | 6.63x | 9.02x |
| 4 | ~288 | 15.468 | 43.160 | 25.680 | 18.62x | 6.67x | 11.21x |

The estimated ARM time exceeds the 31.25 us period even at one joint.
Exact ARM samples would be needed to compare timing distributions.

## Arty timing measurements

START to DONE includes the ARM register write and polling. The full step
also includes the idle check, input and reset writes, and output reads.
Parameters and weights were loaded before the timed runs.

| Architecture | Joints | Metric | Samples | Median (us) | P95 (us) | Max (us) | Over 31.25 us |
|---|---:|---|---:|---:|---:|---:|---:|
| B | 1 | START to DONE | 640 | 9.603 | 9.612 | 9.622 | 0 |
| B | 1 | Full step | 640 | 11.489 | 11.498 | 11.511 | 0 |
| C | 1 | START to DONE | 640 | 9.603 | 9.612 | 9.622 | 0 |
| C | 1 | Full step | 640 | 11.489 | 11.498 | 11.538 | 0 |
| D | 1 | START to DONE | 640 | 9.603 | 9.612 | 9.622 | 0 |
| D | 1 | Full step | 640 | 11.489 | 11.498 | 11.511 | 0 |
| B | 2 | START to DONE | 640 | 9.603 | 9.612 | 9.618 | 0 |
| B | 2 | Full step | 640 | 12.791 | 12.800 | 12.849 | 0 |
| C | 2 | START to DONE | 640 | 18.834 | 18.837 | 18.849 | 0 |
| C | 2 | Full step | 640 | 22.018 | 22.031 | 22.080 | 0 |
| D | 2 | START to DONE | 640 | 9.997 | 10.009 | 10.009 | 0 |
| D | 2 | Full step | 640 | 13.185 | 13.194 | 13.237 | 0 |
| B | 3 | START to DONE | 640 | 9.609 | 9.622 | 9.622 | 0 |
| B | 3 | Full step | 640 | 14.123 | 14.148 | 14.169 | 0 |
| C | 3 | START to DONE | 640 | 28.062 | 28.071 | 28.080 | 0 |
| C | 3 | Full step | 640 | 32.578 | 32.600 | 32.622 | 640 |
| D | 3 | START to DONE | 640 | 19.422 | 19.431 | 19.440 | 0 |
| D | 3 | Full step | 640 | 23.938 | 23.960 | 23.982 | 0 |
| B | 4 | START to DONE | 640 | 9.612 | 9.622 | 9.622 | 0 |
| B | 4 | Full step | 640 | 15.468 | 15.480 | 15.511 | 0 |
| C | 4 | START to DONE | 640 | 37.298 | 37.308 | 37.308 | 640 |
| C | 4 | Full step | 640 | 43.160 | 43.175 | 43.200 | 640 |
| D | 4 | START to DONE | 640 | 19.818 | 19.831 | 19.840 | 0 |
| D | 4 | Full step | 640 | 25.680 | 25.695 | 25.735 | 0 |

## Raw CSVs and reproduction

- B with [one](B1.csv), [two](B2.csv), [three](B3.csv) and [four](B4.csv) joints.
- C with [one](C1.csv), [two](C2.csv), [three](C3.csv) and [four](C4.csv) joints.
- D with [one](D1.csv), [two](D2.csv), [three](D3.csv) and [four](D4.csv) joints.

See the [measurement procedure](../REPRODUCE.md) for building the benchmark and reproducing the captures.
