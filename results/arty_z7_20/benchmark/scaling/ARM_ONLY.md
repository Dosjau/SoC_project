# Cortex-A9 scaling benchmark

Run this on the 32-bit ARM Linux target, such as a PYNQ-Z1 booted into its
normal Linux image. The bundled `scale_arm` is a static ARMv7 hard-float
Linux executable. This mode needs regular user access and no overlay.

```sh
chmod +x scale_arm
sh run_arm.sh arm_capture
```

By default the benchmark runs on CPU 0. Keep other workloads idle during
the run and leave the CPU governor at its normal setting. To repeat the run,
choose a fresh output directory. Set `BENCH_CPU=1` before the command to
measure on the other core and record that choice in the output.

Send back the entire `arm_capture` folder. It contains the binary capture,
`samples.csv` with the raw timings, `summary.csv` with the min, median, P95,
maximum and deadline misses for each joint count, plus a log and metadata.

The sweep covers 1–32 joints with 48 timed steps per count and one warm-up
pass. Each active joint gets a separate Maxon input window. The benchmark
checks each switching index and exact binary32 cost against the reference
outside the timed interval. It uses `CLOCK_MONOTONIC_RAW` around
`fcs_mpc()` with the inputs already in RAM. The timing excludes loading
input files and updating the motor model.

To rebuild on a Cortex-A9 Linux target with G++ installed:

```sh
g++ -O2 -std=c++14 -ffp-contract=off -mcpu=cortex-a9 -marm \
    -mfpu=neon -mfloat-abi=hard -Wno-unknown-pragmas \
    scale.cpp fcs_mpc.cpp -static -o scale_arm
```

The bundled source retains the default team FCS-MPC kernel and increases
only the staged header's joint capacity to 32. Keep `scale_vectors.inc`
identical when comparing with the D8 sweep. Report Linux ARM and bare-metal
Arty timing as separate runs even when they use identical controller inputs.
