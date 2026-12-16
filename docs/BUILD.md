# Reproduce the project

Run commands from the project root unless a directory change is shown. Use a short ASCII path for Vivado and Vitis. Build in a fresh directory so saved captures remain intact. The Windows scripts default to Xilinx 2022.1 under `C:/Xilinx`. Install the matching Digilent board definitions for your target.

## Workstation checks

```sh
python3 -B scripts/verify_submission.py --data-only
python3 -B scripts/verify_submission.py
```

The first command requires Python 3.10+ and the standard library. The second additionally invokes a C++17 compiler with floating-point contraction disabled. It creates two replay formats, compiles the single-joint, shared four-joint and hybrid four-joint tests, and checks AXI-Lite B, C, D and D8. Each AXI-Lite run should print zero index and bitwise cost mismatches. The saved hardware captures test different joint histories. Native execution cannot establish FPGA clock closure or board latency.

## Vitis HLS and Vivado

In PowerShell, set the path to the trace once. The direct-port prototype and AXI-Lite kernels have separate headers and testbenches.

```powershell
$trace = '.\traces\maxon_repeat.csv'
.\scripts\run_single_joint_csim.ps1 -GoldenCsv $trace -Stage csim
foreach ($arch in 'B','C','D') {
    .\scripts\run_single_joint_csim.ps1 -AxiLite -Architecture $arch -Joints 4 -Stage export -GoldenCsv $trace -ReplaySamples 8
}
.\scripts\run_single_joint_csim.ps1 -AxiLite -Architecture D -Joints 8 -Stage export -GoldenCsv $trace -ReplaySamples 8
```

The wrapper stages inputs in a fresh folder and prints its location. Override `-VitisHls` or `-WorkRoot` for other installations. An export includes co-simulation, so the example limits RTL replay. Use `-Stage csim` without `-ReplaySamples` for the full input file. For AXI-Lite, the IP directory is `axi/solution1/impl/ip` under the staged project. Use one extracted IP per build because B, C and D share a catalog identity. The success marker is `SOC_HLS_COMPLETE` followed by the chosen stage.

The HLS target is `xc7z020clg400-1` with a 10 ns clock. The PS board preset and Vivado block-design Tcl configure FCLK0 for 100 MHz. The HLS Tcl, IP constraints and board definitions supply the clock and device settings. There is no separate handwritten top-level XDC for these PS-controlled designs. Generated IP archives must stay intact.

| Target | Build and test route |
|---|---|
| Arty Z7-20 | Use [build_arty.tcl](../results/arty_z7_20/benchmark/build_arty.tcl) with `BOARD_REPO IP_REPO B`, `C`, `D` or `D8`. Follow [REPRODUCE.md](../results/arty_z7_20/benchmark/REPRODUCE.md) for the Cortex-A9 ELF, XSDB selection, capture and audit. |
| PYNQ-Z1, standalone feedback | Import the [D8 XSA](../results/pynq_z1/closed_loop_d8/fcs_mpc_axi_lite_D8.xsa) in Vitis. The [run guide](../results/pynq_z1/closed_loop_d8/) lists the plant source, compiler settings and UART configuration. |
| PYNQ-Z1, Linux | Use [build_overlay.tcl](../pynq/build_overlay.tcl) with the matching PYNQ-Z1 board files and IP. See [overlay and driver instructions](../pynq/). |
| Arty, enlarged buffers | Run [build_d_capacity.ps1](../scripts/build_d_capacity.ps1) with `-Capacity 5461`, then [build_d_capacity_arty.ps1](../scripts/build_d_capacity_arty.ps1) with `-Capacity 5461 -IpRepo <extracted-IP>`. Use the [capacity audit](../results/arty_z7_20/capacity/) for the one-call checks and the [matched sweep](../results/arty_z7_20/capacity/matched_scaling/) for Linux. |

Match the board, bitstream, HWH and register header before launching. Rebuilding can change placement, slack or timing. Preserve tool version, board, PL clock, compiler options and timer boundaries in new comparisons.

## Rebuild the optimization experiments

Each example uses a fresh short directory. The scripts call the installed Vitis HLS and Vivado tools. The unmodified D8 kernel stays under `hls/axi_lite`.

```powershell
$opt = 'report/final/optimization'
python "$opt/01_binding/build.py" . C:/soc_bind --variants baseline fabric
python "$opt/02_level3/build.py" . C:/soc_pair --compact
```

To reproduce the two capacity failures, run the first script with a new directory and `--variants maxDSP`, or the second with a new directory and no `--compact`. Expect placement checks to fail on DSP and LUT capacity respectively. The [operator method](../report/final/optimization/01_binding/method.md) and [paired-loop guide](../report/final/optimization/02_level3/) identify the exact runs and their input sets.

## Interpreting failures

- A mismatch at the first trace row usually warrants checking the reset seed, one-based index mapping, input order and compiler flags. Keep the assigned precision and operation order intact.
- If the register map disagrees, verify the IP library and slot count before issuing any transactions.
- An HLS latency is a schedule estimate. A routed timing report tests clock constraints. A board timer also observes the host work inside its measurement interval. Use [the results guide](../results/) to compare the same intervals.
