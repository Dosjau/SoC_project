# PYNQ-Z1 interfaces

There are three ways to run an experiment on this board. Keep the driver, hardware design and timing definition together.

| Path | Inputs and timing | Hardware |
|---|---|---|
| [replay.py](replay.py) | Python replays recorded measurements for 1–4 slots via PYNQ MMIO. Host timing includes Python overhead. | Four-slot AXI-Lite overlay |
| [closed_loop_d8/](closed_loop_d8/) | Linux C/C++ simulator with software and hardware backends. Optional Python wrapper for state and timing arrays. | Software-only or D8 overlay |
| [Standalone measurements](../results/pynq_z1/closed_loop_d8/) | Vitis application on the Cortex-A9, one plant step per command. The raw serial capture supports the reported feedback results. | D8 XSA and standalone BSP |

## Create an overlay

Use Vivado 2022.1, the [PYNQ-Z1 board files](https://github.com/cathalmccabe/pynq-z1_board_files) and the [matching HLS export](../docs/BUILD.md). From a fresh, short working directory, point `BOARD_REPO` at the board repository and `IP_REPO` at the extracted directory containing `component.xml`.

```sh
vivado -mode batch -source /path/to/project/pynq/build_overlay.tcl -tclargs BOARD_REPO IP_REPO
```

For the eight-slot D8 IP, append `D8` after `IP_REPO`. [build_overlay.tcl](build_overlay.tcl) writes a matched bitstream and HWH in `overlay/` under the name `fcs_overlay` or `fcs_overlay_d8`. Keep both files together. Confirm the board, IP instance, slot count and clock before executing the driver.

For the four-slot overlay on a PYNQ image with MMIO permissions, run from the project root with the overlay copied into `overlay/`.

```sh
python3 pynq/replay.py --bit overlay/fcs_overlay.bit --trace traces/maxon_repeat.csv --joints 4 --samples 128 --output replay_local.csv
```

For D8 use the [closed-loop instructions](closed_loop_d8/). An Arty bitstream is specific to the Arty hardware design.
