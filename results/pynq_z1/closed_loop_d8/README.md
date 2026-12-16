# Bare-metal closed-loop test of D8

This test measures how many motor joints the D8 accelerator (8-joint FCS-MPC IP) can
serve within one 31.25 µs control period (32 kHz). D8 runs in the FPGA fabric, and its
switching commands drive simulated motors (`motor.c`) on the ARM. There is no operating
system. Halfway through each run, the load torque triples without the controller being told.

## Main result

| Question | Joints |
|---|---|
| Are the commands ready within 31.25 µs? (command delay) | **8** (the IP's maximum) |
| Do the commands *and* the motor simulation fit within 31.25 µs? (full loop) | **5** |

At 8 joints the slowest command took 31.13 µs, so the margin is only 0.12 µs.

## Files

| File | Contents |
|---|---|
| `main.c` | Test program |
| `fcs_mpc_axi_lite_D8.xsa` | Hardware platform with the D8 IP |
| `serial_output.txt` | Unedited output of the run reported here |
| [timing.csv](timing.csv) | Eight summary rows transcribed from this log and checked by [verify_submission.py](../../../scripts/verify_submission.py) |

The program also needs the [motor model](../../../arm/) from this repository. Even Malvik Fjeldstad recorded this run after updating the weights. The separate [Linux harness](../../../pynq/closed_loop_d8/) uses a different load profile, weights, current threshold and integration interval. The standalone command timer ends after reading the indices. It excludes cost readback.

## What is tested

The program does one run for each joint count from 1 to 8. Every run starts with the
motors at standstill. Each control step does the following:

1. Read the state of each simulated motor and compute sin and cos of its angle.
2. Write the inputs to D8 over AXI-Lite.
3. Start D8 and wait until it is done.
4. Read the chosen switching state (index 1 to 8) of each joint.
5. Compute the motor voltages and advance each motor model by 31.25 µs.

Two times are measured from the start of step 1:

- **Command delay** (steps 1 to 4): the time from motor state to new commands. This is the
  relevant time for real motors.
- **Full loop** (steps 1 to 5): also includes simulating the motors on the ARM. Real motors
  do not need this work.

A period counts as missed when the measured time exceeds 31.25 µs.

### Test parameters

| Parameter | Value |
|---|---|
| Control period | 31.25 µs |
| Steps per run | 10,000 (312.5 ms simulated) |
| Steps used for timing | 9,800 (the first 200 are warm-up) |
| Load torque | 0.05 N·m, then 0.15 N·m from step 5,000 (156.25 ms) |
| Load torque the controller assumes | 0 N·m throughout (`LOAD_KNOWN = 0`) |
| Speed target of joint *j* | 500 × (1 − 0.08 *j*) rad/s electrical, so 500 down to 220 |
| Current limit | 20 A |

### Cost function weights

| Weight | Value |
|---|---|
| Speed error, prediction steps 1 and 2 | 1.5625 (1 / 0.8²) |
| Speed error, prediction step 3 | 4.6875 (3 / 0.8²) |
| d-axis current error | 5 |
| Switching | 0 |
| d-axis current reference | 0 A |

These weights and the current limit are the same as in the replay tests in the report.

### Motor parameters

All joints use the same motor, and the controller predicts with the same values.

| Parameter | Value |
|---|---|
| Stator resistance | 0.5 Ω |
| Inductance, d and q axis | 0.45 mH |
| Flux linkage | 0.008667 Wb |
| Pole pairs | 7 |
| Inertia | 4.4 × 10⁻⁶ kg·m² |
| Friction | 0 |
| DC voltage | 48 V |

## Results

### Timing

Times are in µs. Missed periods are out of 9,800.

| Joints | Command avg | Command max | Command missed | Full loop avg | Full loop max | Full loop missed |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 11.38 | 11.45 | 0 | 11.96 | 12.05 | 0 |
| 2 | 12.78 | 12.89 | 0 | 13.89 | 14.03 | 0 |
| 3 | 14.39 | 14.52 | 0 | 16.05 | 16.26 | 0 |
| 4 | 15.79 | 15.95 | 0 | 17.99 | 18.29 | 0 |
| 5 | 26.51 | 26.69 | 0 | 29.26 | 29.55 | 0 |
| 6 | 28.08 | 28.26 | 0 | 31.37 | 31.69 | 8,604 |
| 7 | 29.48 | 29.67 | 0 | 33.31 | 33.67 | 9,800 |
| 8 | 30.88 | 31.13 | 0 | 35.26 | 35.65 | 9,800 |

- **Commands:** no period was missed at any joint count.
- **Full loop:** the limit is 5 joints. Simulating the motors takes about 0.55 µs per joint,
  which pushes 6 or more joints over the period.
- **Step from 4 to 5 joints:** the average command delay rises by 10.7 µs here, compared with
  1.4 to 1.6 µs for every other added joint. D8 has four search units, so a fifth joint
  needs a second batch.

### Control quality under the load change

Results from the 8-joint run. Speeds are electrical, in rad/s. Each joint gave the same
values in every run that included it.

| Joint | Target | RMS error before | RMS error after | Largest error after | Peak current before (A) | Peak current after (A) |
|---:|---:|---:|---:|---:|---:|---:|
| 0 | 500 | 7.13 | 10.88 | 22.97 | 16.49 | 3.96 |
| 1 | 460 | 7.64 | 10.71 | 29.22 | 16.49 | 4.63 |
| 2 | 420 | 7.25 | 10.47 | 20.71 | 15.06 | 3.82 |
| 3 | 380 | 7.23 | 10.36 | 20.15 | 15.06 | 3.94 |
| 4 | 340 | 6.72 | 9.85 | 21.04 | 13.58 | 3.91 |
| 5 | 300 | 7.17 | 9.85 | 19.74 | 13.59 | 3.80 |
| 6 | 260 | 7.43 | 9.89 | 23.61 | 12.06 | 3.91 |
| 7 | 220 | 7.55 | 10.02 | 21.17 | 12.06 | 4.08 |

- **RMS error before** covers steps 4,000 to 4,999. **RMS error after** and **largest error
  after** cover steps 5,000 to 9,999, including the load change itself.
- **Peak current before** includes the start from standstill. Peak current is the magnitude
  of the d and q currents together.
- The load change raised the RMS speed error from 6.7–7.6 to 9.9–10.9 rad/s. The largest
  error was 29.22 rad/s.
- The current stayed below the 20 A limit at the end of every step.

## Limitations

- **The motors wait for the controller.** The simulation pauses while D8 computes, and each
  command takes effect without delay. With real motors, a command would arrive up to about
  one period late. Missed periods are counted but do not affect the tracking results.
- **Sensor reading and gate outputs are not included.** At 8 joints, the 0.12 µs margin
  leaves almost no time for them.
- **The maximum times are the slowest observed**, not a guaranteed worst case.
- **The decisions are not compared with a reference here.** The program only checks that
  each index is between 1 and 8. Correctness was tested separately.

## Reproduce

Requires Vitis 2022.1 and the board that the `.xsa` was built for.

1. Create a standalone platform from `fcs_mpc_axi_lite_D8.xsa` for `ps7_cortexa9_0`.
2. Create an empty C application on it. Add `main.c`, and `motor.c` and `motor.h` from `arm/`.
3. Add `m` to the linker libraries and set the optimisation level to `-O2`.
4. Build, open the serial port at 115200 baud, and run with **Launch Hardware**.
5. The program prints one block per joint count and ends with `DONE`.

The test settings are constants at the top of `main.c` and at the start of `main()`.
Timing depends on the compiler settings, so small differences from the tables are expected.

## AI assistance

`main.c` was drafted with AI assistance (Claude and Gemini), and this README with Claude.
