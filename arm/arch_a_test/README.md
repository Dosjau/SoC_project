# Architecture A on the Cortex-A9

Run from this directory on a 32-bit ARM Linux target with GCC, G++, Bash and the repository's `hls/axi_lite` sources. The build uses Cortex-A9, NEON, hard-float ABI, `-O2` and `-ffp-contract=off`.

```sh
bash build_sweep.sh
./bench_a golden_replay.txt my_arm_timing.csv
```

[build_sweep.sh](build_sweep.sh) raises the slot limit to 32 in a generated header under `build_sweep/`. [bench_a.cpp](bench_a.cpp) measures the software controller. [golden_replay.txt](golden_replay.txt) holds the test inputs. [arch_a_timing.csv](arch_a_timing.csv) is Even's archived measurement. Pass a new output name to preserve it.

This experiment times solver calls. The [feedback benchmark](../../results/pynq_z1/closed_loop_d8/) also updates the plant. Use the [matched Arty sweep](../../results/arty_z7_20/benchmark/scaling/arty/) for same-size hardware comparisons.
