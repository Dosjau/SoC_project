# FCS-MPC accelerator for multi-motor control

**ECE4810J · Group 4 · Fall 2026 · Shanghai Jiao Tong University**

How many motors can a Zynq-7020 update in a 31.25 µs period? We implemented the same three-step finite control set model predictive controller on a Cortex-A9 and in FPGA logic. Each joint has its own previous switching state. Four search units in D8 process eight joints in two batches.

[File guide](docs/FILES.md) · [Build and test](docs/BUILD.md) · [Results and measurement boundaries](results/README.md) · [Optimization](report/final/optimization/) · [Closed loop](results/pynq_z1/closed_loop_d8/)

## What the measurements establish

| Experiment | Observation | Included in the timer |
|---|---|---|
| [Arty Z7-20, D8 replay](results/arty_z7_20/d8/mixed/) | **8 joints**, 30.680 µs maximum in 320 steps | Write 48 changing inputs, launch, poll, read indices and costs |
| [PYNQ-Z1, D8 command delay](results/pynq_z1/closed_loop_d8/) | **8 joints**, 31.13 µs maximum in 9,800 timed steps | Prepare simulated motor states and trigonometric inputs, run D8 and read indices |
| [PYNQ-Z1, complete simulation step](results/pynq_z1/closed_loop_d8/timing.csv) | **5 joints**, 29.55 µs maximum. At 6 joints, 8,604 of 9,800 steps missed. | Command delay plus the ARM motor update |
| [Arty, Linux capacity sweep](results/arty_z7_20/capacity/matched_scaling/) | **5,461 records** in one launch, 20.323 **ms** median versus 371.242 ms on ARM | FPGA round trip using a separate large-buffer design versus single-threaded CPU solver |

The two boards use different benchmark programs. Neither test includes real sensors or gate outputs. The closed-loop program advances simulated time by exactly one period even if computation runs late. All maxima are observed values.

## Team contributions

| Contributor | Work and source files |
|---|---|
| Dayana Khegay | [Simulink plant and reference controller](Simulink_model/), motor parameters, [Maxon reference data](traces/) and final report revision |
| Eskil Troneng | [C motor model](arm/) including inverter voltage mapping, current, speed and rotor angle updates |
| Even Malvik Fjeldstad | [Architecture A benchmarking](arm/arch_a_test/), ARM scaling measurements, [Linux feedback harness](pynq/closed_loop_d8/) and [standalone PYNQ-Z1 test and capture](results/pynq_z1/closed_loop_d8/) |
| Anastasiia Ianke | [HLS kernels and AXI-Lite IP](hls/), [Arty integration and timing](results/arty_z7_20/), independent-state tests, capacity study, [D8 operator and loop optimizations](report/final/optimization/) and initial technical report |

## Run the checks without a board

Use Python 3.10+ and a C++17 compiler named `g++`, or set `CXX` to its executable. From the repository root or the extracted project directory, run

```sh
python3 -B scripts/verify_submission.py
```

On Windows use `python` in place of `python3`. For an audit of captured data without compiling C++, add `--data-only`. The script runs the host-side Python tests, checks the serial summary, audits five eight-joint captures and compares the paired LEVEL3 run to its control. Full mode also compiles seven configurations in temporary storage and replays all 9,601 rows against the AXI-Lite variants. No FPGA programming occurs.

## From motor measurements to commands

1. The host supplies d/q currents, electrical speed, speed target and the cosine and sine of the electrical angle. The plant state lives in [motor.c](arm/motor.c). A replay takes those inputs from a CSV.
2. [The controller](hls/axi_lite/fcs_mpc.cpp) predicts 8 first states, 64 prefixes and 512 complete sequences. It scores speed tracking, d-axis current, switching and an overcurrent penalty. Weights depend on the experiment.
3. The minimum-cost sequence determines the first command. The controller returns a one-based switching index and a binary32 cost. On a tie it keeps the incumbent. A diagnostic call can therefore check whether a slot retained its own last index.
4. In feedback mode the host converts the index to the three inverter bits, advances each simulated motor and uses the updated state at the next step.

| Build | Active slots per call | Parallel searches | Batches at full occupancy |
|---|---:|---:|---:|
| A, ARM software | Host-dependent | One thread | Sequential software |
| B, replicated | 4 | 4 | 1 |
| C, shared | 4 | 1 | 4 |
| D, hybrid | 4 | 2 | 2 |
| D8, extended hybrid | 8 | 4 | 2 |
| Capacity build | 5,461 | 4 | 1,366 |

The [1–32 joint sweep](results/arty_z7_20/benchmark/scaling/arty/) uses a second host call at joint nine. The capacity experiment instead enlarges the on-chip buffers. A batch inside the accelerator and a host invocation are different units of work.

## Optimization decisions

The single-joint pipeline reduced simulated latency from 1,236 to 618 cycles. In D8, mapping floating-point addition to logic reduced routed DSP usage from 140 to 68 and increased LUT usage from 38,206 to 41,728. The least margin observed on D8-fabric was 19 ns. The paired LEVEL3 design at II = 1 exceeded LUT capacity. Its compact II = 2 variant matched the control's median step time, so the standard D8 implementation remains the default. See the [measurements, diffs and placement maps](report/final/optimization/).

## Submission and provenance

The [submission instructions](submission/README.md) describe the source archive, file inventory and validation. The repository retains the [earlier report snapshot](https://github.com/Dosjau/SoC_project/tree/f8f8b4ee12763efc4181b6138d6910f6724caf5e/report/final) and [defence materials](https://github.com/Dosjau/SoC_project/tree/1c2289dbf68614ec346d6e65b4ae9b6b193a7feb/report/defence) for provenance. Those documents predate the final PYNQ-Z1 run. The report revised by Dayana is a separate deliverable.

Team files record assistance from Claude and Gemini in the ARM and closed-loop work. OpenAI ChatGPT/Codex assisted with HLS C++ development, optimization changes, test and build scripts, measurement analysis, figures, documentation and integration. See the [project references](report/related_work.md) and source comments for attribution.
