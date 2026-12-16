# D8 feedback harness on Linux

This is Even Malvik Fjeldstad's Linux experiment. It compares a compiled C++ controller with memory-mapped D8 using the same motor model. The [published PYNQ-Z1 results](../../results/pynq_z1/closed_loop_d8/) came from a separate standalone application.

## Software-only run

Use an unprivileged Linux shell with Bash, GCC and G++ supporting C++17. Start in this directory and keep the repository layout intact. The optional Python wrapper requires NumPy.

```sh
bash build.sh
./cl_bench sw 8 4800
```

The build produces `cl_bench` and `libcl.so`. Pass 1–8 joints and more than 100 steps because the CLI excludes the first 100 from its statistics. It writes `timing_sw_N8.csv` for the example above. Each run with the same backend and joint count replaces that file. Host results on an ordinary Linux machine only verify functionality.

```python
import cl
t, states, timing_us = cl.run(backend="sw", n_joints=8, t_sim=0.15)
assert states.shape == (4800, 8, 5)
print(cl.TIMING_NAMES, timing_us[100:].mean(axis=0))
```

## Hardware backend on PYNQ-Z1

Build the [D8 overlay](../README.md) with the eight-slot HLS IP. Load its matched BIT/HWH pair on the board through PYNQ before accessing registers. The code maps the accelerator via `/dev/mem`. Use an account with the appropriate board permissions. Verify the base address in `ip_dict` instead of assuming the default.

```python
from pynq import Overlay
import cl
ol = Overlay("/path/to/fcs_overlay_d8.bit")
address = ol.ip_dict["fcs_mpc_0"]["phys_addr"]
_, sw, _ = cl.run(backend="sw", n_joints=8)
_, hw, timing = cl.run(backend="hw", n_joints=8, base_addr=address)
print(cl.bit_exact(sw, hw))
```

The CLI equivalent after programming is `./cl_bench hw 8 4800 BASE_HEX`. Replace `BASE_HEX` with the verified hexadecimal address. The Python comparison returns True or the first different step, joint and field. A feedback mismatch can change all later measurements. Start debugging at the first differing sample.

## Files and timing

| File | Role |
|---|---|
| [build.sh](build.sh) | Compiles both backends with the D8 slot count and links the library and executable |
| [cl.h](cl.h) | Array widths, timer API and backend interface |
| [cl_loop.cpp](cl_loop.cpp) | Generates setpoints, prepares inputs, invokes a controller, checks indices and advances the plant |
| [cl_sw.cpp](cl_sw.cpp) | Calls the same AXI-Lite C++ kernel in software |
| [cl_hw.c](cl_hw.c), [xfcs_mpc_hw.h](xfcs_mpc_hw.h) | Register access, packed indices, control bits and polling timeout |
| [cl_timer.c](cl_timer.c) | Uses the assumed 325 MHz ARM global timer when accessible, with a monotonic-clock fallback |
| [cl.py](cl.py) | Exposes `run` and `bit_exact` through ctypes. Import it from this directory. |

The five logged fields are electrical speed, d current, q current, switching index and cost. The CLI writes raw ticks. Python converts them to µs. The total starts before input preparation and ends after the motor update, including logging and index validation. Parameter updates are timed separately. The software backend reports solver time in `start_done`.

| Setting | Linux harness here | Standalone serial capture |
|---|---|---|
| Motor integration | 10 substeps per period | 1 step per period |
| Current penalty threshold | 15 A | 20 A |
| Weights in header order | 1, 5, 10, 2, 0 | 1.5625, 4.6875, 5, 0, 0 |
| Load torque | 0 to 0.15 N·m at 50 ms, model informed | 0.05 to 0.15 N·m at 156.25 ms, controller assumes zero |
| Speed command | Reversal at 100 ms | Fixed positive reference for each joint |
| Returned data used by host | Index and cost | Index only |

These workloads answer different questions. Do not combine their latency distributions. The source comments record Claude assistance in drafting this harness.
