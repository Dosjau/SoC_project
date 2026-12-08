# Full-step FPGA scaling on Arty Z7-20

This experiment uses the capacity-5461 bitstream for every measurement. A single AXI-Lite start processes the active joints in one frame. Capacity counts addressable joints with independent state. It does not imply 5,461 parallel compute engines.

The 16 sizes and the two Maxon frames match Even's ARM experiment. At each size, one warm-up pair precedes ten measured pairs. Frame 0 resets the previous switching indices from their seeds. Frame 1 continues with the state produced by frame 0. Both implementations check every switching index and every binary32 cost against the recorded reference after each call, including warm-up.

## Physical results

The Arty Z7-20 ran a PYNQ image with Linux 5.15.19 and a 100 MHz PL clock. Even's Cortex-A9 measurements used Linux 5.4.0. Across the 16 matched sizes the FPGA full-step median was lower in every case. At 5,461 joints it was 20.323 ms versus 371.242 ms on ARM, a factor of 18.27. The measured median from start to completion polling at this size was 12.816 ms. All 320 paired measurements are in [paired_samples.csv](results/paired_samples.csv). See the [per-size summary](results/comparison.csv) and [latency plot](results/latency.png). The shaded bands mark the observed minimum and maximum.

In the matched series 1, 2 and 4 joints passed the 31.25 µs deadline in all 20 calls each. Every call at the other 13 sizes missed it. The separate [deadline check](results/deadline_gap/summary.csv) tested 5, 6 and 7 joints on the same board and bitstream. Five passed all 20 times (maximum 30.818 µs). Six missed all 20 times (minimum 32.024 µs). Seven and eight also missed all 20 times. This is an observed deadline boundary for this capacity-5461 implementation and Linux driver. The earlier D8 used a different bitstream.

All 420,662 joint outputs in the matched sweep and all 396 in the extra check matched the reference, counting warm-ups. The board produced one switching index and one cost per joint.

## Timing

The Linux FPGA driver pins itself to CPU 0 and takes timestamps with `CLOCK_MONOTONIC_RAW`. The full interval starts before the idle check, includes the joint count, six input words per joint, the reset flag, start, completion polling, and reading every packed index and cost into host memory. The start-to-done interval includes software polling. The 100 MHz clock is the PL clock. All Linux times are wall-clock measurements and can include scheduling delays.

Programming the PL, staging the data in host memory, writing the fixed motor parameters, weights and seeds, and checking the returned data happen outside the timed interval. Even's ARM interval brackets one CPU call with inputs already in memory. Median speedup divides his median by the median full FPGA step at the same size. A deadline miss is any full step longer than 31.25 µs.

## Run on the board

1. On the workstation run `python prepare.py NEW_DIRECTORY`. The script verifies the fixture manifest and bitstream before copying the matched files.
2. Transfer the staged directory to the Arty running PYNQ. From that directory build the driver with `gcc -O2 -std=gnu11 -Wall -Wextra -Werror capture.c -o capture_linux -lrt`.
3. From the board's PYNQ login shell run `sudo --preserve-env=XILINX_XRT,BOARD /usr/local/share/pynq-venv/bin/python3 run_linux.py`. The loader checks the bitstream identity, HWH register address and clock. The driver writes `results.bin`; its return status, log and board information are recorded alongside it.
4. On the workstation run `python compare.py results.bin arm_results.zip results` with Even's original archive. The decoder requires a successful capture and all 320 measured frames, and cross-checks the ARM summary against its raw samples. The two CSVs contain paired samples and per-size statistics.
5. To reproduce the separate deadline check, repeat steps 2 and 3 in a fresh copy of the staged directory and add `-DCHECK_DEADLINE_GAP` to GCC's options. Decode this capture with `python deadline_gap.py results.bin`. It has no matching ARM rows.
