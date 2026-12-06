#!/usr/bin/env python3
"""Verify the on-board result buffer and write individual samples as CSV."""

import argparse
import csv
import struct
from pathlib import Path


HEADER = struct.Struct("<18I")
JOINT_COUNT = struct.Struct("<I")
ROW = struct.Struct("<7I")
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("buffer", type=Path)
parser.add_argument("csv_file", type=Path)
parser.add_argument("--joints", type=int, choices=range(1, 5), help="expected active joint count")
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
offset = len(data) - count * ROW.size
if (samples, repeats, count) != (128, 5, 640) or offset not in (HEADER.size, HEADER.size + JOINT_COUNT.size):
    raise SystemExit(f"Unexpected result layout, {samples=} {repeats=} {count=} {len(data)=}")
has_joint_count = offset != HEADER.size
joints = JOINT_COUNT.unpack_from(data, HEADER.size)[0] if has_joint_count else 4
if not 1 <= joints <= 4 or (args.joints is not None and args.joints != joints):
    raise SystemExit(f"Unexpected active joint count {joints}")

with args.csv_file.open("w", encoding="ascii", newline="") as out:
    writer = csv.writer(out)
    columns = (
        "repeat", "trace_k", "start_to_done_ticks", "step_ticks", "packed_indices",
        "cost_0_bits", "cost_1_bits", "cost_2_bits", "cost_3_bits",
    )
    writer.writerow((*columns, "active_joints") if has_joint_count else columns)
    for i, (start_ticks, step_ticks, indices, *costs) in enumerate(ROW.iter_unpack(data[offset:])):
        repeat, k = divmod(i, samples)
        if not 0 < start_ticks <= step_ticks:
            raise SystemExit(f"Invalid timing at repeat {repeat + 1}, k={k}: {start_ticks}/{step_ticks}")
        record = (repeat + 1, k, start_ticks, step_ticks, f"0x{indices:08x}",
                  *(f"0x{cost:08x}" for cost in costs))
        writer.writerow((*record, joints) if has_joint_count else record)

print(f"{count} measured rows, {count * joints} golden joint outputs checked")
print(f"ARM_PLL_CTRL=0x{arm_pll:08x}, ARM_CLK_CTRL=0x{arm_clk:08x}, "
      f"FPGA0_CLK_CTRL=0x{fpga_clk:08x}, GT_CTRL=0x{timer_ctrl:08x}, "
      f"CLK_621_TRUE=0x{clk_621_true:08x}, SCTLR=0x{sctlr:08x}")
