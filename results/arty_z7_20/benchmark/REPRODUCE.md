# Arty Z7-20 Cortex-A9 benchmark

The same ARM ELF replays Maxon `k=0..127` against each 100 MHz FCS-MPC
AXI-Lite bitstream. Each active joint receives the same trace. The ELF
supports one to four active joints and validates one warm-up and five
measured replays. Each replay resets the active slots to index 1 on its
first row and checks all active indices and exact binary32 costs.

The Cortex-A9 reads its global timer at 325 MHz. On the tested Arty the
50 MHz PS input feeds ARM PLL multiplier 26 and ARM clock divisor 2.
The global timer ticks at half the ARM rate with prescaler 0. Check the
clock register readbacks printed by `decode_capture.py`. The published captures
reported ARM PLL control `0x0001a008`, ARM clock control `0x1f000200`,
FCLK0 control `0x00200500` and global timer control `0x00000001`.

- `start_to_done_ticks` runs from the timer read just before writing
  `AP_START` through the timer read after observing `AP_DONE` in the
  polling loop. It includes the MMIO start and polling overhead.
- `step_ticks` runs from the timer read before the control-register idle
  check until after reading the indices and costs for the active joints. It includes
  the input and reset writes. Initial parameter loading, validation and
  writing the report buffer all happen outside these measurements.
- Divide ticks by 325 for microseconds. The 32 kHz control period is
  31.25 µs. JTAG transfers occur before or after the measured program.

## Build the Arty bitstreams

Use the Digilent Arty Z7-20 board files with Vivado 2022.1. The script
uses the `xc7z020clg400-1` part, 100 MHz FCLK0 and the Zynq GP0 interface.
Run from the repository root in PowerShell. Use a short ASCII temporary
directory for the Vivado project.

```powershell
$repo = (Get-Location).Path
$bench = Join-Path $repo 'results/arty_z7_20/benchmark'
$vivado = 'C:/Xilinx/Vivado/2022.1/bin/vivado.bat'
$boardRepo = 'C:/Xilinx/Vivado/2022.1/data/boards/board_files'
$arch = 'B'
$zip = Join-Path $repo "results/ip/fcs_mpc_arch_$($arch.ToLowerInvariant())_ip.zip"
$work = Join-Path ([System.IO.Path]::GetTempPath()) ('arty-' + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $work | Out-Null
Expand-Archive $zip (Join-Path $work 'ip')
Copy-Item (Join-Path $bench 'build_arty.tcl') $work
Push-Location $work
try {
    & $vivado -mode batch -source build_arty.tcl -tclargs $boardRepo ip $arch
    if ($LASTEXITCODE) { throw 'Vivado build failed' }
} finally {
    Pop-Location
}
```

Use a fresh build directory for each variant and repeat with `$arch = 'C'`.
For D, set `$arch = 'D'` and replace `$zip` with the D package from the
[HLS export instructions](../../../docs/BUILD.md#vitis-hls-and-vivado).
Vivado writes `overlay/fcs_arty_<arch>.bit`, the matching HWH and the
routed reports under the build directory. Check setup and hold slack
and confirm the AXI-Lite base address is `0x40000000` in the HWH.

## Rebuild the ARM executable

Run in this directory with the Vitis 2022.1 ARM bare-metal tools on PATH.

```powershell
python -B generate_vectors.py
arm-none-eabi-gcc -mcpu=cortex-a9 -marm -O2 -Wall -Wextra -Werror -fno-unwind-tables -fno-asynchronous-unwind-tables -ffreestanding -nostdlib '-Wl,--build-id=none,-z,max-page-size=0x1000' -T ocm.ld start.S benchmark.c -o benchmark.elf
```

## Capture one architecture

Copy `capture.tcl`, `benchmark.elf` and the selected Arty bitstream to a
fresh short ASCII directory. Run from that directory with the board
connected by JTAG. Use the Digilent serial shown by `jtag targets`.
The tested board already had the Arty PS clock setup, ARM system mode,
the MMU and instruction/data caches enabled, a running global timer and
the identity mappings checked in `capture.tcl`. Start from a board with
those settings before running the capture.

```powershell
$serial = 'replace-with-your-Digilent-JTAG-serial'
xsdb.bat capture.tcl fcs_arty_d.bit $serial 4
```

The script checks the board, the live CPU mode and attributes of its
memory mappings. It halts the two ARM cores, backs up the borrowed OCM
window `0xffff1000..0xffffbfff`, programs PL over JTAG, and runs the
benchmark on core 0. After the capture it restores the OCM bytes and
processor registers and resumes the previously running cores. A successful
capture prints `BENCH_CAPTURE_COMPLETE`.

The last argument is the active joint count (1–4, default 4). Run each
architecture and count in a fresh capture directory. Pass each captured
buffer to the decoder and name its CSV by architecture and count, such
as `D4.csv`.

```powershell
python -B decode_capture.py results.bin D4.csv --joints 4
```

## Recheck the comparison

Run from this benchmark directory with the three CSV files.

```powershell
python -B compare_latency.py --b B.csv --c C.csv --d D.csv --timer-hz 325000000
```

The script revalidates the switching indices and cost bits against Maxon
and computes the median, nearest-rank P95 and maximum for each timing.
The [published sweep](sweep/latency_sweep.md) has all twelve captures
`B1.csv` through `D4.csv`. Use the same command with the capture directory
for a new sweep.

```powershell
python -B compare_latency.py --sweep-dir sweep --timer-hz 325000000
```

## Validate four independent joint histories

The functional test uses 128 frames with one Maxon window per AXI-Lite
slot, beginning at rows 0, 1000, 2500 and 6000. It seeds the slots from
their corresponding previous switching indices (1, 3, 7 and 6) and
compares each slot's output index and binary32 cost against Maxon.
After each frame, a separate step with zero weights and no reset checks
that a tie retains each slot's most recent index with zero cost. The
test communicates over JTAG and records functional results.
The [published report](mixed/mixed_joint_report.md) links to the captured
logs, decoded CSVs and input vectors for B, C and D.

Generate the vectors from this benchmark directory. Copy
`verify_mixed.tcl`, the vectors and the selected Arty bitstream to a
short ASCII directory and run XSDB there with the initialized Arty
connected. Set `$work` to that directory before running the commands.

```powershell
python -B mixed_joint_vectors.py generate "$work/mixed_vectors.txt"
Copy-Item verify_mixed.tcl $work
```

```powershell
xsdb.bat verify_mixed.tcl fcs_arty_d.bit $serial mixed_vectors.txt *> D.log
```

From the benchmark directory, audit the log and save its decoded rows.
Repeat with the B and C bitstreams and the corresponding log names.

```powershell
python -B mixed_joint_vectors.py audit "$work/D.log" "$work/D.csv"
```

## Eight-joint hybrid D8

D8 reuses four parallel search datapaths for two groups of up to four.
It uses a separate AXI-Lite IP catalog ID and an eight-slot register map.
From the repository root, export the IP with Vitis HLS 2022.1.

```powershell
.\scripts\run_single_joint_csim.ps1 -AxiLite -Architecture D -Joints 8 -Stage export -GoldenCsv .\traces\maxon_repeat.csv -ReplaySamples 2
```

Use that export or the [published D8 package](../d8/xilinx_com_axi_lite_d8_fcs_mpc_1_0.zip)
as `$zip` in the Arty build command above. Set `$arch = 'D8'` before
launching Vivado.
Check timing at 100 MHz and the `0x40000000` AXI-Lite base in the HWH.
Build the ARM executable with the D8 register header from the extracted
IP. Set `$driver` to the directory that contains its `xfcs_mpc_hw.h`.

```powershell
python -B generate_vectors.py
arm-none-eabi-gcc -mcpu=cortex-a9 -marm -O2 -Wall -Wextra -Werror -fno-unwind-tables -fno-asynchronous-unwind-tables -ffreestanding -nostdlib '-Wl,--build-id=none,-z,max-page-size=0x1000' -DFCS_MPC_BENCH_D8 -I $driver -T ocm.ld start.S benchmark.c -o benchmark.elf
```

Run the capture from a fresh short ASCII directory with that executable,
the D8 bitstream and `capture.tcl`. The D8 benchmark checks all eight
indices and costs for the first 128 Maxon inputs. It records three
replays after one warm-up, which fits the result buffer in OCM.

```powershell
xsdb.bat capture.tcl fcs_arty_d8.bit $serial 8
python -B decode_capture.py results.bin D8.csv --joints 8
python -B compare_latency.py --d8 D8.csv --timer-hz 325000000
```

### D8 with eight independent inputs

Use the same D8 bitstream. Generate the mixed Maxon vectors and add
`-DFCS_MPC_BENCH_D8_MIXED` to the D8 ARM compiler command.

```powershell
python -B mixed_joint_vectors.py generate-d8-header vectors_d8_mixed.inc
```

The eight Maxon windows start at rows 0, 1000, 2500, 4500, 6000, 6500,
7500 and 8000. One warm-up and five measured passes use 64 rows from
each window. The benchmark checks a reset with indices 1 through 8 and
verifies all eight outputs against Maxon. A zero-weight call after each
frame checks that every slot retains its previous index and reports zero
cost. Those diagnostic calls run outside the timed interval.

```powershell
xsdb.bat capture.tcl fcs_arty_d8.bit $serial 8 mixed
python -B decode_capture.py results.bin D8_mixed.csv --joints 8
python -B mixed_joint_vectors.py audit-d8 D8_mixed.csv --timer-hz 325000000
```
