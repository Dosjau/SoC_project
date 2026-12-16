# Recorded Maxon scenario

[maxon_repeat.csv](maxon_repeat.csv) is a single 9,601-row trajectory. The first and last samples occur at 0 and 0.300 s. Rows are spaced 31.25 µs apart. The input file stays unchanged across the archived replays.

| CSV fields | Meaning |
|---|---|
| `k, t` | Sample index and time in seconds |
| `id, iq` | Rotating-frame currents in amperes |
| `ct, st` | Cosine and sine of the electrical angle |
| `we, we_ref` | Electrical speed and reference in rad/s |
| `prev_idx, idx, cost` | Previous and selected one-based indices and reference score |
| `gg1` through `gg6` | Gate outputs associated with the selected state |

From the root, `python3 scripts/check_trace.py traces/maxon_repeat.csv` validates the file. Add `--replay-output golden.txt --replay-with-cost` for the AXI-Lite testbench. The generator reorders fields for the kernel. Do not copy raw CSV columns into the memory map in CSV order.

For mixed D8, each joint uses a 64-row window starting at 0, 1000, 2500, 4500, 6000, 6500, 7500 or 8000. Five measured passes give 320 frames and 2,560 joint decisions. The feedback test instead generates its next inputs from the model.
