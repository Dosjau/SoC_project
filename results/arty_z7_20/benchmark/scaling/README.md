# D8 scaling versus Cortex-A9

The D8 IP uses four parallel search datapaths for as many as eight slots per
call. This benchmark compares the same FCS-MPC prediction and cost on one
Cortex-A9 core and through the D8 AXI-Lite accelerator for every joint count
from 1 through 32. For counts above eight, the host sends consecutive calls of
up to eight joints and reloads the previous switching indices for those joints.
It validates both a single IP call and reuse of the physical slots.

## What the timer measures

- **ARM** starts just before the C++ `fcs_mpc()` call and ends after the call
  returns. The CPU inputs are already staged in RAM. The build uses the same
  default AXI-Lite C++ kernel and floating-point flags as the team's Linux
  Architecture A test, with room for 32 joints in its staged header.
- **FPGA round trip** starts before the first idle check and ends after
  reading all the indices and costs. It includes every AXI-Lite input write,
  START/DONE transaction and the per-batch state reload above eight joints.
  Parameters and weights are loaded beforehand.
- **START to DONE** sums those intervals across the FPGA calls in a step and
  includes the host's register write and polling.

Both routes receive the same eight consecutive frames from separate windows
of the Maxon trace. There is one warm-up and six measured passes per count,
or 48 timed steps each. The benchmark checks each switching index and exact
binary32 cost outside the measured intervals. It aborts on a mismatch.
The output reports the maximum measured latency against 31.25 µs and the
median of each route to identify any CPU/FPGA crossover. The control-plant
update is outside both measurements.

To collect the Cortex-A9 baseline independently on Linux, use the
[ARM-only recipe](ARM_ONLY.md). It uses the same vectors and timing boundary
as the ARM measurement in the paired run.

## Previously measured baselines

These are from separate runs. B and D8 timings include MMIO on Arty bare
metal. The published Architecture A timings come from the team's Linux
test. The rows use the fastest measured Arty architecture at each published
count. The paired benchmark above is intended to remove the difference in
run environments.

| Joints | Arty IP | Arty median (µs) | Arty max (µs) | ARM Linux median (µs) |
|---:|:---:|---:|---:|---:|
| 1 | B | 11.489 | 11.511 | 72.497 |
| 2 | B | 12.791 | 12.849 | 144.295 |
| 3 | B | 14.123 | 14.169 | 217.348 |
| 4 | B | 15.468 | 15.511 | 288.474 |
| 8 | D8 | 30.609 | 30.680 | 577.257 |

Sources: [Arty joint-count sweep](../sweep/latency_sweep.md),
[Arty D8 mixed inputs](../../d8/mixed/README.md) and
[Architecture A timings](https://github.com/Dosjau/SoC_project/blob/3eec5066308595fe4ce55bd60e2ba2c01513094a/arm/arch_a_test/arch_a_timing.csv).

## PYNQ-Z1 with Linux

Build the PYNQ-Z1-specific D8 overlay with Vivado 2022.1 using the published
[D8 IP](../../d8/) and the installed PYNQ-Z1 board files. The batch arguments
for [build_overlay.tcl](../../../../pynq/build_overlay.tcl) are
`BOARD_REPO IP_REPO d8`; use a fresh short ASCII directory and extract the
IP ZIP to the root of `IP_REPO`. Confirm that routed timing meets 100 MHz.

Stage a statically linked Linux executable and the matching overlay:

```powershell
.\prepare.ps1 -PynqLinux -Bitstream <path-to-fcs_overlay_d8.bit>
```

In the staging directory, the files required on the board are
`fcs_overlay_d8.bit`, `fcs_overlay_d8.hwh`, `scale_arm`, `run_pynq.py` and
`scale.py`. Use the board's PYNQ Python environment with permission to load
overlays and map the controller. From the directory holding those files:

```bash
chmod +x scale_arm
pynq_python=$(command -v python3)
sudo -E taskset -c 0 "$pynq_python" run_pynq.py --output pynq_capture
```

The loader verifies the D8 IP identifier and base address before loading the
overlay, then checks the 100 MHz clock. It writes the raw capture,
`samples.csv`, `summary.csv`, a log and clock/affinity metadata.
Linux scheduling can increase the observed maximum. Treat these numbers
as PYNQ Linux results, with the bare-metal run reported separately.

## Arty Z7-20 with bare metal

Use the [existing Arty capture prerequisites](../REPRODUCE.md) and its D8
bitstream. The Cortex-A9 global timer runs at 325 MHz in this configuration.
From this directory, stage an ELF and the known D8 bitstream:

```powershell
.\prepare.ps1 -Bitstream <path-to-fcs_arty_d8.bit>
```

From the resulting staging directory, with XSDB and Python on PATH:

```powershell
xsdb.bat capture.tcl fcs_arty_d8.bit <board-serial> 32 scale
python -B scale.py decode results.bin samples.csv summary.csv
```

The XSDB capture checks the clock and memory configuration, saves and
restores the Cortex-A9 registers and working OCM bytes, and verifies that the
benchmark completed. The benchmark also saves and restores the VFP state.
