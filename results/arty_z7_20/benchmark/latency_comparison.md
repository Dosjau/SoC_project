# Arty Z7-20 FCS-MPC latency comparison

Measured on the same board at 100 MHz PL and 325 MHz ARM global timer. The same ARM executable ran one warm-up and five measured passes over Maxon k=0..127 with four active joints. Outputs were checked for each joint against the golden indices and cost bits.

START to DONE includes the ARM register write and polling. The full step also includes the idle check, input and reset writes, and output reads. Parameters and weights were loaded before the timed runs.

| Architecture | Metric | N | Median (us) | P95 (us) | Max (us) | Over 31.25 us |
|---|---|---:|---:|---:|---:|---:|
| B | START to DONE | 640 | 9.572 | 9.591 | 9.591 | 0 |
| B | Full step | 640 | 15.449 | 15.458 | 15.486 | 0 |
| C | START to DONE | 640 | 37.357 | 37.391 | 37.391 | 640 |
| C | Full step | 640 | 43.225 | 43.255 | 43.295 | 640 |
| D | START to DONE | 640 | 19.772 | 19.778 | 19.791 | 0 |
| D | Full step | 640 | 25.637 | 25.649 | 25.686 | 0 |

B had the lowest median full-step latency. B and D completed every
measured step within the 31.25 us period. C exceeded it on every step.

The raw CSVs are available for [B](B.csv), [C](C.csv) and [D](D.csv).
See the [measurement procedure](REPRODUCE.md) for reproduction steps.
