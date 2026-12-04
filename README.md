# SoC_project

This is the repository connected to the final project of the course SoC design. All C-code for programming the SoC and other relevant files is to be uploaded here such that everyone has the opportunity to see the progress and coordinate the code.

## Code overview

| File | Owner | What it does |
|---|---|---|
| `Simulink_model/Maxom_fcs_noncascaded.slx`, `Simulink_model/PMSMpara.m` | Dayana | Simulink reference (controller + Simscape motor) |
| `hls/` (planned) | Anastasiia | FCS-MPC controller. Option B proposes preprocessed dq currents, speeds and angle terms with per-joint parameters. The exact interface and state encoding on the wire are pending. The float source also serves as the ARM baseline. |
| `arm/motor.c`, `arm/motor.h` | Eskil | Discrete PMSM model. Input: 3-bit switching state and load torque. Output: phase currents, rotor angle and speed. Keeps one state per motor, so N motors can be simulated. |
| `vivado/block_design.tcl` | Even | Block design: Zynq PS, AXI DMA, controller IP and cycle counter. Produces the bitstream (`.bit`, `.hwh`). |
| `arm/closed_loop.c` | Even | Closed-loop driver on the board: steps the motor models, sends their states to the controller, receives the decisions and logs results to `results/`. |

## Maybe files?
| File | Owner | What it does |
|---|---|---|
| `arm/sil_main.c` | Eskil | Closed loop on the PC (motor model + float controller) without the board. Reference for the board results. |
| `scripts/compare.py` | Eskil | Compares results with the golden traces (RMS error, plots). |

## P2 status on 2 December 2026

GitHub baseline [`4a58525`](https://github.com/Dosjau/SoC_project/tree/4a585258fb0b890f17f7d3c078b5a1e2f76bcbc8) contains the Simulink reference and the C PMSM model. The milestone report from 27 November records AXI-Lite passthrough and AXI DMA loopback with TLAST on PYNQ-Z1. The repository has no controller source, golden CSVs, block design, closed-loop driver or timing results at that baseline. G3 and G4 still need evidence for the real controller. A local GCC smoke check using the C plant reproduced all five rows of the milestone's open-loop table for switching word `010`.

Before freezing the interface, P1, P2 and P3 need to agree on the following details.

- The team plan schedules a horizon-1 baseline with seven candidates, then horizon 2. Algorithm specification v1 describes the eight-state horizon-3 Simulink controller. Trace metadata should name the model revision, horizon, state order, joint parameters and reset conditions. A horizon-1 or horizon-2 run needs reference traces generated for that configuration.
- Option B in specification v1 is recommended. The exact types, input order, reset behavior and packet layout are open. The C plant takes packed `Sa:Sb:Sc` bits. For reference indices 1 through 8, the packed codes are `0, 4, 6, 2, 3, 1, 5, 7`. Keep that mapping explicit in the integration contract.
- Section 9 prints a speed conversion factor of 19.89436. Section 5's equation gives `7 * 2π / 60 ≈ 0.7330 (rad/s)/rpm`. Use the exported `we` and `we_ref` ranges for sizing the fixed-point fields and confirm the units with P1.
- The checked-in model still contains a reference to `EasyGo_Machine_lib`. Confirm that the exact model revision used for trace export runs on the team's Simulink installation. The existing `main.c` smoke demo also reads an uninitialized loop counter, so its output is unreliable.

### Check golden CSVs

Run this from the repository root after P1 exports the traces.

```powershell
python scripts/check_trace.py traces/maxon_repeat.csv
```

The checker verifies the Option B columns, finite numeric values, sample order
and timing, and consistency of `idx` with `gg1..gg6`. It accepts both the full
specification schema and the compact controller export used by
`maxon_repeat.csv`. When provided, `prev_idx` must match the preceding decision
and `cost` must be nonnegative. It prints the measured range of each Option B
input. The default timestamp tolerance is 0.5 µs and can be overridden with
`--time-tolerance` in seconds. Use one file per uninterrupted scenario.

### Run the single-joint P2 kernel

#### First single-joint C-sim

For this first local experiment, use the float Option B interface and the
eight-state, horizon-3 controller in algorithm specification v1. This is the
configuration under test here. The team still needs to choose the baseline for
the architectural comparison and freeze the board interface.

1. Use the interface declared in `hls/fcs_mpc.h` for the controller and
   testbench. The testbench relies on the listed field order for aggregate
   initialization. The float implementation is in `hls/fcs_mpc.cpp`.

   `ct` and `st` are already computed. Speeds are the numerical controller
   inputs from the specification. `vd_scale` and `vq_scale` are
   `Ts * Vdc / Ld` and `Ts * Vdc / Lq`. Output is the spec index 1 through 8.
   The test interface defines `reset=true` to initialize the previous index to
   1 before processing the sample on that same call.
2. In `hls/fcs_mpc.cpp`, begin with the state table in spec §4 and check that
   zero-based table offsets and one-based output indices have distinct roles.
   Then implement the voltage increments from §5.5. At `ct=0, st=-1`, state
   `100` gives zero d increment and a positive q increment.
3. Implement and hand-check a single prediction step and its cost using §5.6–7.
   The speed update uses the **new** q current. The speed weight is 1.5625 on
   steps 1–2 and 4.6875 on step 3. Apply the current penalty only above the
   squared current limit. Keep the controller prediction equations distinct
   from the C plant equations, which include back-EMF and cross-coupling.
   From rest with the nominal parameters and `ct=0, st=-1`, one step of state
   `100` should give `id=0`, `iq≈2.22222 A`, and `we≈10.0540 rad/s`.
4. Implement the exhaustive search in §5.8 in the reference state order. Use
   the repeated previous state as the initial best, keep the current best on
   equality, and save the winning first index after the search. Start without
   pruning or performance directives. Keep each candidate's predicted values
   local to that candidate path.
5. Run `tests/tb_fcs_mpc.cpp`. Its eight checks include a zero-demand reset,
   both active switching polarities, two exact ties that retain state across
   calls, and reset behavior. The ±100 inputs at zero initial speed are beyond
   the three-step speed attainable from rest with these parameters. States
   `100` and `011` give the largest q increments in their respective directions and
   zero d increment. The tie fixtures set voltage scales to zero deliberately.
   The current-limit check holds a feasible 20 A and penalizes candidates that exceed it.
6. Once the smoke tests pass, compare every decision with P1's matching
   Simulink trace. Reset once at the start of each scenario and apply samples
   in order. Record the first mismatching row and total mismatch count before
   introducing fixed point or changing the HLS schedule.

Run this from the repository root.

```powershell
.\scripts\run_single_joint_csim.ps1
```

Expect eight `PASS` lines. A mismatch makes the testbench return a nonzero exit
code. The wrapper stages each run in a fresh temporary directory and prints
its location for finding `vitis_hls.log` and the C-sim report. Use
`-WorkRoot` to select an existing ASCII directory if needed. The installed
Vitis HLS 2022.1.2 launch failed to read its Tcl configuration from the
Nextcloud path containing Cyrillic and emoji.

#### Replay one golden scenario

Use an uninterrupted P1 trace starting from the reference reset with
the nominal Maxon controller parameters, horizon 3 and the eight v1 states.
The same testbench validates the eight smoke cases, resets once at the
start of replay and reports the first differing `k` and total mismatch count.

```powershell
.\scripts\run_single_joint_csim.ps1 -GoldenCsv .\traces\maxon_repeat.csv
```

#### Run C/RTL co-simulation and implementation

The Windows runner supports all stages from the same source and testbench.

```powershell
.\scripts\run_single_joint_csim.ps1 -Stage cosim
.\scripts\run_single_joint_csim.ps1 -Stage impl
```

Use Vitis HLS and Vivado 2022.1, the installed versions found on this machine. The runner targets the PYNQ-Z1 part `xc7z020clg400-1` at 10 ns. Create a Tcl configuration with the actual team filenames, top function and a fresh output project path. Paths in the configuration are relative to the launch directory. An ASCII working path can help if the Windows toolchain has trouble with Unicode paths.

```tcl
set top fcs_mpc
set sources [list hls/fcs_mpc.cpp]
set testbench [list hls/tb_fcs_mpc.cpp]
set tb_data [list traces/maxon_speed_step.csv]
set project build/hls_single_joint
set stage cosim
# Optional overrides for real source/testbench include or compile flags.
# set source_flags {-I...}
# set tb_flags {-I...}
# Optional directives file for a team-defined architecture or solution.
# set directives hls/directives/C.tcl
```

```powershell
$env:SOC_HLS_CONFIG = (Resolve-Path .\p2-local.tcl).Path
& 'C:/Xilinx/Vitis_HLS/2022.1/bin/vitis_hls.bat' -f scripts/run_hls.tcl
```

Stages `csim`, `synth`, `cosim`, `export` and `impl` run cumulatively through the selected step. `export` packages the IP. `impl` also runs out-of-context Vivado implementation. The full block design needs its own placed-and-routed timing report. Record HLS latency, II and resource counts from `solution1/syn/report`, co-sim status from `solution1/sim/report` and timing from implementation. At 100 MHz the 31.25 µs control period gives 3,125 cycles. Measure the complete start-to-done path in PL for the board result.

The CSV checker was exercised on synthetic data covering all eight switching
indices and malformed inputs. Vitis HLS 2022.1.2 ran all eight smoke checks
and reproduced all 9,601 switching indices in the supplied
[`maxon_repeat.csv`](traces/maxon_repeat.csv). The trace spans 0.300 s at
32 kHz. See the [C-sim log](results/hls/single_joint/maxon_repeat_csim.log).

The separately supplied AXI-Lite `fcs_mpc.cpp` reproduced all 9,601
indices and all 9,601 single-precision costs exactly in Vitis HLS C-sim.
The experimental build used a temporary interface header reconstructed
for the test with `MAX_JOINTS=4`. Its HLS estimate at a 10 ns target was
3,665 cycles for four joints, 41 DSP and seven 18-Kbit BRAMs. The cycle
estimate excludes software register accesses. Reports are in
[`results/hls/axi_lite_candidate`](results/hls/axi_lite_candidate/).
The original AXI-Lite header and board-level measurements are still pending.

### Team-derived AXI-Lite build

The local variant in `hls/axi_lite` keeps the supplied level-by-level solver
and its configurable weights, switching penalty and cost output. Two
instances run together for slots 0–1 and again for slots 2–3. Each active
slot retains its own state. The local header uses the reconstructed
`MAX_JOINTS=4` configuration and must be reconciled with the team header
before adopting the board register map.

```powershell
.\scripts\run_single_joint_csim.ps1 -AxiLite -Stage csim -GoldenCsv .\traces\maxon_repeat.csv
.\scripts\run_single_joint_csim.ps1 -AxiLite -Stage export -GoldenCsv .\traces\maxon_repeat.csv -ReplaySamples 8
.\scripts\run_single_joint_csim.ps1 -AxiLite -Stage impl -GoldenCsv .\traces\maxon_repeat.csv -ReplaySamples 8
```

#### Export IP for B, C and D

Run these commands from the repository root in PowerShell with Vitis HLS
2022.1 available. All three builds use the same four-slot AXI-Lite interface
and testbench. B uses four simultaneous search datapaths, C uses one shared
datapath, and D uses two datapaths that process the joints in pairs.

Prebuilt Vivado IP packages are available for [B](results/ip/fcs_mpc_arch_b_ip.zip)
and [C](results/ip/fcs_mpc_arch_c_ip.zip). Both passed C/RTL co-simulation,
and their generated AXI-Lite register maps match D. The PYNQ overlays for
B and C still need board testing.

```powershell
.\scripts\run_single_joint_csim.ps1 -AxiLite -Architecture B -Stage export -GoldenCsv .\traces\maxon_repeat.csv -ReplaySamples 8
.\scripts\run_single_joint_csim.ps1 -AxiLite -Architecture C -Stage export -GoldenCsv .\traces\maxon_repeat.csv -ReplaySamples 8
.\scripts\run_single_joint_csim.ps1 -AxiLite -Architecture D -Stage export -GoldenCsv .\traces\maxon_repeat.csv -ReplaySamples 8
```

The launcher defaults to D when `-Architecture` is omitted. After C/RTL
co-simulation, each run writes an IP ZIP under `axi/solution1/impl/ip/`
in the temporary workspace printed by the launcher. Each ZIP has the same
Vivado catalog ID. Extract one ZIP per IP repository and select the intended
repository for each Vivado build. Rebuild the PYNQ overlay for each variant
using the steps below.

The [Arty Z7-20 hardware benchmark](results/arty_z7_20/benchmark/latency_comparison.md)
compares B, C and D at 100 MHz using the same Maxon trace and Cortex-A9 timer.
The [measurement procedure](results/arty_z7_20/benchmark/REPRODUCE.md)
includes the board build and data capture steps.

#### Validation of the AXI-Lite D build

The full test repeats the trace across four independent slots and checks each
index and each cost bit pattern. The implementation run uses the first eight
rows for RTL replay and also exercises odd joint counts and independent resets.

The full Vitis C-sim matched all 38,404 indices and bitwise costs across
the four slots. XSIM passed the state checks and all 32 golden decisions
from the eight-row prefix.

| AXI-Lite implementation | HLS worst-case cycles at 10 ns | XSIM maximum cycles | HLS DSP |
|---|---:|---:|---:|
| Team source with one shared search | 3,665 | — | 41 |
| Two parallel searches | 1,961 | 2,804 | 76 |

The measured XSIM maximum is 321 cycles below the 3,125-cycle period.
Host-side register transfers and latency on the board still need measurement.
Reports are in [`results/hls/axi_lite_dual`](results/hls/axi_lite_dual/).

The two-search variant met 100 MHz out of context after Vivado routing.
Setup WNS was +0.574 ns and hold slack was +0.047 ns, with zero failing
endpoints and zero routing errors. Routed usage was 19,957 LUT, 20,914 FF,
76 DSP and 12 BRAM tiles. The package is
`build/axi_lite_dual/xilinx_com_axi_lite_fcs_mpc_1_0.zip` with catalog ID
`xilinx.com:axi_lite:fcs_mpc:1.0`.

The generated `CTRL` map for this four-slot build is below. The arrays follow
row-major order and use IEEE-754 float words, except for the packed one-byte
indices. Slot 0 occupies the low byte. The offsets are relative to the
IP's assigned AXI base address. The
[generated driver header](results/hls/axi_lite_dual/xfcs_mpc_hw.h) lists the
interrupt and control bits as well.

| Offset | Register or array | Layout |
|---|---|---|
| `0x000` | `AP_CTRL` | Start on bit 0, done on bit 1 |
| `0x010` | `prev_init` | Four one-based indices in one 32-bit word |
| `0x018` | `idx_out` | Four one-based indices in one 32-bit word |
| `0x020` | `w` | Five float words |
| `0x040` | `cost_out` | Four float words |
| `0x050` | `n_joints` | Active slot count, 1–4 |
| `0x058` | `reset` | Nonzero seeds active slots from `prev_init` |
| `0x080` | `x` | Four rows of six float words |
| `0x100` | `par` | Four rows of eight float words |

#### Single-joint measurements at a 10 ns target

| Variant | HLS latency (cycles) | XSIM latency / interval (cycles) | Estimated clock period (ns) | HLS LUT | HLS FF | HLS DSP |
|---|---:|---:|---:|---:|---:|---:|
| Original nested search | 1,241 | 1,236 / 1,237 | 10.235 | 23,622 | 15,835 | 30 |
| Current pipelined search | 622 | 618 / 619 | 8.695 | 21,631 | 15,104 | 135 |
| Pipelined with `config_op fmul -impl meddsp` | 628 | Pending | 8.695 | 25,488 | 16,013 | 81 |

Both co-simulations passed all eight smoke checks. The pipelined loop starts
one candidate every cycle. The complete top accepts a new joint sample every
619 cycles in XSIM. Both implementations picked the same switching index over
4,096 generated single-precision input samples in a native comparison,
including resets and consecutive periods. Raw reports are in
[`results/hls/single_joint`](results/hls/single_joint/).

The pipelined variant met the 100 MHz clock out of context after Vivado
placement and routing. Setup WNS was +1.057 ns and hold slack was +0.049 ns,
with zero failing endpoints. Routed usage was 7,979 LUT, 10,672 FF, 135 DSP,
and zero BRAM tiles. The packaged IP is available locally at
`build/single_joint/xilinx_com_hls_fcs_mpc_1_0.zip`.

The generated IP uses `ap_ctrl_hs` and direct ports. The PYNQ AXI/DMA
wrapper and complete board design still need system-level integration and timing.

### PYNQ-Z1 AXI-Lite integration

The overlay connects the team-derived IP to Zynq PS GP0 at a 100 MHz FCLK0.
Build it in a fresh short ASCII directory with Vivado 2022.1. Use the
[PYNQ-Z1 board files](https://github.com/cathalmccabe/pynq-z1_board_files/tree/dea92bf484c0168a387cd652bbaed54855662cb5),
which are linked from the
[PYNQ board-settings documentation](https://pynq.readthedocs.io/en/latest/overlay_design_methodology/board_settings.html).

```powershell
$repo = (Get-Location).Path
$ipZip = Join-Path $repo 'results/ip/fcs_mpc_arch_c_ip.zip'
$work = Join-Path $env:TEMP ('pl-' + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $work | Out-Null
git clone https://github.com/cathalmccabe/pynq-z1_board_files.git "$work/boards"
git -C "$work/boards" checkout dea92bf484c0168a387cd652bbaed54855662cb5
Expand-Archive $ipZip "$work/ip"
Copy-Item "$repo/pynq/build_overlay.tcl" "$work/build_overlay.tcl"
Push-Location $work
& 'C:/Xilinx/Vivado/2022.1/bin/vivado.bat' -mode batch -source build_overlay.tcl -tclargs boards ip
Pop-Location
```

For B, set `$ipZip` to `results/ip/fcs_mpc_arch_b_ip.zip` under the
repository root. For D, use the ZIP from the D export. Start each overlay
build in a fresh work directory.
Vivado writes the matching
`fcs_overlay.bit` and `fcs_overlay.hwh` under `$work/overlay`.
Use them together on the PYNQ-Z1. Run the following in the board's Python
environment with access to PYNQ MMIO.

```bash
python3 replay.py --bit fcs_overlay.bit --trace maxon_repeat.csv --joints 4 --samples 128 --output timing.csv
```

This loads the overlay, prints FCLK0 and checks byte ordering with distinct
reset indices before replay. It checks every output index and float cost
against the trace and records host
write time, start-to-observed-done time, read time, and total per batch.
The host timing includes Python and Linux scheduling. The start-to-done
column includes polling overhead. Use `--samples 0` for the full trace.

The full PYNQ-Z1 design met timing after routing in Vivado 2022.1.2 at
100 MHz. Setup WNS was +0.424 ns and hold slack was +0.028 ns. The HWH maps
the IP to `0x40000000` and connects both GP0 ACLK and the IP to FCLK0.
The checked bitstream and HWH are available locally in
`build/pynq_z1/`. The reports are in `results/pynq_z1/`.
The generated project uses the reconstructed four-slot register layout.
The Python replay passed desktop MMIO tests and matched the full trace
when connected to a native C++ register emulator. Physical board replay
and end-to-end timing are pending.

### Four-joint shared datapath (architecture C)

`fcs_mpc_multi4` processes four slots in sequence with the same prediction,
cost and search used by the single-joint top. Each slot has independent
parameters and a persistent previous switching index. Keep slot order
stable across control periods. `reset=true` resets all four slots before
processing that batch. The outputs use specification indices 1 through 8.

```powershell
.\scripts\run_single_joint_csim.ps1 -Joints 4 -Stage cosim
.\scripts\run_single_joint_csim.ps1 -Joints 4 -Stage impl
```

The four-joint testbench checks mixed inputs and parameters, independent
history under exact ties, permutation after reset, and reset of every slot.
The eight single-joint C-sim cases still pass with the shared C++ code.
On the host, 512 decisions matched four independent runs of the single-joint
top using different parameters in every slot and periodic resets.
The v1 golden CSV represents one joint and can be replayed with `-Joints 1`.

The four-joint build pipelines the voltage setup and uses
`config_op fmul -impl meddsp`. Its three `ap_memory` ports address slots 0–3.
`inputs_q0` is 192 bits and `params_q0` is 224 bits. Pack the IEEE-754 float
fields in the order in `hls/fcs_mpc.h`, starting from bits 31:0.
`indices_d0` writes a 32-bit switching index for each slot. The controller
uses the `ap_ctrl_hs` handshake and a separate per-batch reset input.

| Four-joint build | HLS latency (cycles) | XSIM latency / interval (cycles) | HLS DSP |
|---|---:|---:|---:|
| Initial sequential voltage setup, default multipliers | 2,889 | 2,881 / 2,882 | 135 |
| Pipelined voltage setup, medium-DSP multipliers | 2,525 | 2,509 / 2,510 | 81 |

Both builds passed all five C/RTL test cases. The optimized core's 2,509
cycles correspond to 25.09 µs at 100 MHz, leaving 616 cycles of compute
latency margin in a 3,125-cycle period. The XSIM measurements cover the core
and its memory interfaces. The board design still needs an AXI/DMA adapter
and a system-level timing measurement.
The source reports are in [`results/hls/multi4`](results/hls/multi4/).

Both builds also met 100 MHz out of context after placement and routing.
The optimized core used 11,222 LUT, 12,136 FF, 81 DSP and zero BRAM tiles.
Setup WNS was +1.008 ns and hold slack was +0.049 ns. There were no
unrouted nets. The initial core used 7,978 LUT, 10,875 FF and 135 DSP,
with setup WNS of +1.010 ns. The optimized IP package is available locally
at `build/multi4/xilinx_com_hls_fcs_mpc_multi4_1_0.zip`.

Compare C (shared), B (replicated) and D (hybrid) using the same source,
inputs, word length and clock. Check the schedule and resources to confirm
that each implementation produced the intended sharing or replication.

### Four-joint hybrid datapath (architecture D)

`fcs_mpc_multi4_hybrid` uses two independent instances of the same search
datapath. It computes slots 0 and 1 concurrently, then slots 2 and 3. It
uses the same memory ports, field layout, per-slot state and reset semantics
as C. Each pair is loaded through the existing memory ports before the
two searches run.

```powershell
.\scripts\run_single_joint_csim.ps1 -Joints 4 -Architecture D -Stage impl
```

The HLS flow uses the same multiplier directive and selects the hybrid top
in the existing five-case testbench. A separate native comparison matched
all 1,024 decisions between C and D, including mixed parameters, resets and
exact ties.

| Four-joint architecture | Compute datapaths | HLS latency (cycles) | XSIM latency / interval (cycles) | HLS DSP |
|---|---:|---:|---:|---:|
| C, shared | 1 | 2,525 | 2,509 / 2,510 | 81 |
| D, hybrid | 2 | 1,271 | 1,263 / 1,264 | 162 |

The hybrid top passed all five C/RTL cases and has the same 17 RTL port
names, directions and widths as C. D uses single-port memories explicitly
so both architectures have the same external memory bandwidth. The XSIM
latency is 12.63 µs at 100 MHz. This leaves 1,862 cycles in a 3,125-cycle
control period before board integration overhead. Reports are in
[`results/hls/multi4_hybrid`](results/hls/multi4_hybrid/).

Vivado met 100 MHz out of context after placement and routing. Setup WNS
was +0.486 ns and hold slack was +0.048 ns. D used 22,522 LUT, 24,688 FF,
162 DSP and zero BRAM tiles. All routable nets were routed. The checked
package is available locally at
`build/multi4_hybrid/xilinx_com_hls_fcs_mpc_multi4_hybrid_1_0.zip`.

Vitis HLS and Vivado cover the PYNQ-Z1 path. ModelSim can provide an additional RTL simulation. OpenROAD is applicable to a separate ASIC experiment with a supported standard-cell library. Quartus, DESim and Scilab can support separate work on Intel hardware or software models.

AI assistance was used for the status review, float implementation, interface declarations, CSV checker, Vitis HLS launch scripts and host-side smoke and trace-replay testbench.
