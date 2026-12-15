# ARM Linux benchmark for the 5,461-joint Arty experiment

On a Zynq-7020 running 32-bit ARM Linux (e.g. PYNQ-Z1), open a terminal in this directory and run:

```sh
chmod +x arm_capacity
sh run_arm_capacity.sh arm_results
```

The output directory must be new. Send back `arm_results/raw.csv`, `summary.csv`, `metadata.txt`, `fixture_check.log` and `run.log`. The runner checks the SHA-256 hashes of the executable and all inputs and pins the process to CPU 0 with `taskset`. Set `BENCH_CPU` to choose another available core. Linux, the timing source and available CPU frequency information are recorded in the metadata.

The default sweep covers **1, 2, 4, 8, 9, 16, 32, 64, 128, 256, 512, 1,024, 2,048, 4,096, 5,460 and 5,461 joints**. Each size uses one warm-up pair and ten measured pairs. To change the sample count or the selected sizes:

```sh
SIZES=8,5461 REPEATS=20 sh run_arm_capacity.sh arm_two_sizes
```

Any integer from 1 through 5,461 is valid. `SIZES=all` runs every integer in that range and performs substantially more work.

## What is timed

Each raw row measures **one single-threaded CPU call to `fcs_mpc()` for all N active joints**. Two readings of `CLOCK_MONOTONIC_RAW` bracket the call. The elapsed time includes any Linux preemption. Input loading, checks, CSV writes and printing occur outside the timed interval. Each pair starts with frame 0 (`reset=1`, one seed per joint) and continues with frame 1 (`reset=0`, previous indices retained). The next pair restarts from the same seeds.

For N joints the benchmark uses the first N slots of the two Maxon frames from the 5,461-joint physical Arty capture. The kernel uses the team's default software path with its CPU array bound raised to 5,461. Outputs are checked after every call, including warm-up. Every one-based switching index and every binary32 cost bit must match the corresponding recorded golden value. The first mismatch terminates the run.

`raw.csv` records joint count, repeat (one-based), frame, reset, duration in ns and whether the duration is at most 31,250 ns. `summary.csv` pools both frames at each N and reports the min, median, nearest-rank p95, max in microseconds and deadline misses. Keep the CPU call scope explicit when comparing with PL measurements. The published full-capacity PL HLS cycle estimate excludes host I/O.

## Rebuild or check on a workstation

The supplied executable targets ARMv7 Cortex-A9 hard-float Linux and is statically linked. Rebuild from the repository with GCC or on the board:

```sh
python3 build.py --compiler arm-linux-gnueabihf-g++ --output arm_capacity_rebuilt
```

The build stages the canonical kernel and changes only the default CPU capacity in its header. The ZIP includes the matching kernel sources. To run a **correctness check** on an x86 Linux workstation:

```sh
python3 build.py --native --compiler g++ --output /tmp/arm_capacity_host
mkdir host_check
/tmp/arm_capacity_host fixtures host_check 2
```

The prebuilt ARM target and the host correctness check are separate. The host check passed all 16 default sizes and detected a deliberately altered golden index. Measure Cortex-A9 latency on the board using the first command sequence.
