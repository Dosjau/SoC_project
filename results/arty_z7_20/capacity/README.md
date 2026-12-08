# Single-invocation capacity on Arty Z7-20

This study extends the four-datapath D8 design on the XC7Z020. Each
invocation uses its own on-chip buffers for all joint inputs, parameters,
initial indices, retained indices and outputs. The four datapaths evaluate
successive groups within one AXI-Lite START/DONE transaction.

## Board result

The largest working configuration for this memory layout was **5,461
joints per invocation**. Vivado routed the complete design at 100 MHz.
The [timing report](timing_routed.rpt) shows +0.158 ns setup slack and
+0.015 ns hold slack. The [utilization report](utilization_routed.rpt)
shows 38,730 of 53,200 LUTs, 126 of 140 BRAM tiles and 140 of 220 DSPs.

On the physical Arty the first two full-capacity calls matched all
**10,922** expected switching indices and costs. The third call matched
all **5,461** retained indices with zero cost. Each call started once
and completed with AP_DONE. The [XSDB log](board_5461/capture.log),
[audit](board_5461/audit.log) and binary comparisons preserve the result.
The tested bitstream is stored in the
[local build directory](../../../build/arty_z7_20/dcap5461/) with its HWH
and generated register header. The bitstream SHA-256 is
`6833160af3fd7dc9f99f26cf55140600299e1f1ee33fa376681ef809074c76f6`.

The HLS schedule estimates 1,303,174 cycles (13.032 ms at 100 MHz) at
full capacity, excluding host I/O. This is a functional capacity test.

## Memory boundary

| Configured joints | Input words | AXI controller RAMB36E1 | Total HLS BRAM estimate in 18 Kb units |
|---:|---:|---:|---:|
| 5,461 | 32,766 | 108 | 240 |
| 5,462 | 32,772 | 140 | 304 |

The device provides 140 36 Kb block RAM tiles. Vivado out-of-context
synthesis of the AXI controller confirmed that the input buffer alone
changes from 32 to 64 RAMB36E1 primitives between these two configurations.
At 5,462 joints the AXI buffers alone consume the available tiles,
while the search datapaths and the retained state also require BRAM.
The full 5,462-joint design failed Vivado's placement resource check
at 56,696 LUTs against 53,200 available. The same buffer allocation also
used 140 AXI RAMB36E1 cells at 7,168, 7,680 and 8,192 joints. The full
7,168-joint design failed the placer resource check at 58,959 LUTs.
The capacity applies to this four-datapath BRAM-backed design.

- [HLS 5,461](hls_5461.rpt) and [HLS 5,462](hls_5462.rpt)
- [Vivado AXI controller 5,461](axi_bram_5461.rpt) and [Vivado AXI controller 5,462](axi_bram_5462.rpt)
- [Full-design resource errors at 5,462 joints](drc_5462.txt) and [at 7,168 joints](drc_7168.txt)

## Reproduce the build and capture

From the repository root, export the IP with Vitis HLS and build the
Arty block design with Vivado 2022.1. Use a short ASCII temporary root.

```powershell
.\scripts\build_d_capacity.ps1 -Capacity 5461
.\scripts\build_d_capacity_arty.ps1 -Capacity 5461 -IpRepo <HLS-work>/p/s/impl/ip
```

The Vivado script assigns the full address range from the generated IP
metadata. Prepare a fixture from the matching HLS driver header and
Vivado hardware handoff. Copy the bitstream and XSDB script to the
same staging directory before running the capture.

```text
python -B scripts/d_capacity_board.py prepare <HLS-work>/p/s/impl/misc/drivers/fcs_mpc_v1_0/src/xfcs_mpc_hw.h <Vivado-work>/overlay/fcs_arty_dcap5461.hwh 5461 <staging>/vectors
xsdb.bat verify_d_capacity.tcl fcs_arty_dcap5461.bit <board-serial> vectors
python -B scripts/d_capacity_board.py audit <staging>/vectors
```

The capture uses one START/DONE per complete frame. It replays two
consecutive Maxon frames from distinct start rows and checks every
switching index and binary32 cost. A third call with zero weights
and reset disabled checks whether every slot retains its previous
switching index.
