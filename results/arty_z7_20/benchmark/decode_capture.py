#!/usr/bin/env python3
"""Verify the on-board result buffer and write individual samples as CSV."""

import argparse
import csv
import struct
from pathlib import Path


HEADER = struct.Struct("<18I")
ROW = struct.Struct("<7I")
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("buffer", type=Path)
parser.add_argument("csv_file", type=Path)
args = parser.parse_args()
data = args.buffer.read_bytes()
(
    magic, status, samples, repeats, count, failed_repeat, failed_sample,
    expected_indices, indices, expected_cost, cost, failed_slot,
    arm_pll, arm_clk, fpga_clk, timer_ctrl, clk_621_true, sctlr,
) = HEADER.unpack_from(data)

if magic != 0x4D504342:
    raise SystemExit(f"Benchmark did not finish, magic=0x{magic:08x}")
if status:
    raise SystemExit(
        f"status={status}, repeat={failed_repeat}, k={failed_sample}, slot={failed_slot}, "
        f"indices=0x{indices:08x}/0x{expected_indices:08x}, cost=0x{cost:08x}/0x{expected_cost:08x}, "
        f"SCTLR=0x{sctlr:08x}"
    )
if (samples, repeats, count) != (128, 5, 640) or len(data) != HEADER.size + count * ROW.size:
    raise SystemExit(f"Unexpected result layout, {samples=} {repeats=} {count=} {len(data)=}")

with args.csv_file.open("w", encoding="ascii", newline="") as out:
    writer = csv.writer(out)
    writer.writerow((
        "repeat", "trace_k", "start_to_done_ticks", "step_ticks", "packed_indices",
        "cost_0_bits", "cost_1_bits", "cost_2_bits", "cost_3_bits",
    ))
    for i, (start_ticks, step_ticks, indices, *costs) in enumerate(ROW.iter_unpack(data[HEADER.size:])):
        repeat, k = divmod(i, samples)
        if not 0 < start_ticks <= step_ticks:
            raise SystemExit(f"Invalid timing at repeat {repeat + 1}, k={k}: {start_ticks}/{step_ticks}")
        writer.writerow((repeat + 1, k, start_ticks, step_ticks, f"0x{indices:08x}",
                         *(f"0x{cost:08x}" for cost in costs)))

print(f"{count} measured rows, {count * 4} golden comparisons passed")
print(f"ARM_PLL_CTRL=0x{arm_pll:08x}, ARM_CLK_CTRL=0x{arm_clk:08x}, "
      f"FPGA0_CLK_CTRL=0x{fpga_clk:08x}, GT_CTRL=0x{timer_ctrl:08x}, "
      f"CLK_621_TRUE=0x{clk_621_true:08x}, SCTLR=0x{sctlr:08x}")
