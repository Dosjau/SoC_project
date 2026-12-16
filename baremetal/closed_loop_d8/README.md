# Closed loop on D8 without Linux or PYNQ

Boots the board straight from SD, closes the loop between the D8 IP and the motor
model in `arm/motor.c`, and checks every control step against the 31.25 µs period.
The same `BOOT.BIN` fits the PYNQ-Z1 and the Arty Z7-20.

## Run it

1. Format a microSD card as FAT32 and copy `sd/BOOT.BIN` to it. The name must stay `BOOT.BIN`.
2. Set the boot jumper (JP4) to SD and insert the card.
3. Optional: open the board's USB serial port at 115200 baud (8N1) to watch the run.
4. Power on. The green DONE LED shows that the bitstream is loaded.
5. After `DONE` on the serial port (or about a minute without one), power off and read the card:
   - `SUMMARY.TXT`: the table and the result
   - `TIMING.CSV`: every control step of every run, in ticks of 1/325 µs
   - `MOTORS.CSV`: speed, currents and decisions of all eight joints

## What is measured

| Part | In the control step? |
|---|---|
| Read the motor state, compute sin and cos of the rotor angle | yes (`prepare`) |
| Write the inputs over AXI-Lite | yes (`write`) |
| Start D8 and wait for AP_DONE | yes (`start_done`) |
| Read indices and costs | yes (`read`) |
| Simulate the motors on the ARM | no (`plant`) |
| Rewrite model parameters when the load changes (step 1600) | no (`param_write`), reported separately |

`control` in the CSV spans the first four rows. P2's published 30.6 µs full step covers
writes, D8 and reads. It does not include sin and cos.

Each run has 4,800 steps after 200 warm-up steps. D8 runs with 1 to 8 joints, twice:

- **strongly ordered** writes wait for each AXI response, as in P2's benchmark and under Linux
- **posted** writes use the ARM's device memory type and do not wait for each one

Every D8 run is compared bit for bit with P2's kernel running on the ARM.

## Limits

- The motor model waits while the controller computes, so each decision takes effect at once.
  On a real motor it would arrive up to one period later.
- The slowest observed step is not a proven worst case.

## Rebuild

`./build.sh` on Ubuntu 24.04 or WSL (packages are listed at the top). It downloads Xilinx's
2022.1 boot loader and BSP sources and Digilent's Arty Z7-20 `ps7_init`, both pinned. The
bitstream is D8-baseline from `report/final/optimization/D8_Arty_DSP_experiment.zip`.
Use `BIT=path/to/d8.bit ./build.sh` for another one.

`cl_loop.cpp`, `cl_sw.cpp`, `motor.c` and `fcs_mpc.cpp` are the unmodified files used on the PYNQ.

## AI assistance

The files in this folder were drafted with Claude and belong in the report's AI
acknowledgment. The HLS kernel and the D8 bitstream were not changed.
