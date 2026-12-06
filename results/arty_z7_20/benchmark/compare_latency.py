#!/usr/bin/env python3
"""Recheck Arty AXI-Lite benchmark output against Maxon and compare latencies."""

import argparse
import csv
import math
import statistics
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(PROJECT / "pynq"))
from replay import PERIOD_NS, read_trace


def load_timings(path, golden, repeats, joints=4):
    observed_steps = {}
    start_to_done = []
    full_step = []
    expected_steps = list(golden)
    index_mask = (1 << (8 * min(joints, 4))) - 1
    with path.open(newline="", encoding="utf-8-sig") as file:
        for row in csv.DictReader(file):
            repeat = int(row["repeat"])
            step = int(row["trace_k"])
            if int(row.get("active_joints", 4)) != joints:
                raise ValueError(f"{path.name}: expected {joints} active joints")
            seen = observed_steps.setdefault(repeat, [])
            if len(seen) == len(expected_steps) or step != expected_steps[len(seen)]:
                raise ValueError(f"{path.name}: unexpected row order at repeat={repeat}, k={step}")
            seen.append(step)
            index, cost = golden[step]
            packed = int(row["packed_indices"], 0)
            if packed != (index * 0x01010101 & index_mask):
                raise ValueError(f"{path.name}: switching index mismatch at repeat={repeat}, k={step}")
            if joints == 8 and int(row["packed_indices_high"], 0) != packed:
                raise ValueError(f"{path.name}: upper switching index mismatch at repeat={repeat}, k={step}")
            for joint in range(max(joints, 4)):
                expected_cost = cost if joint < joints else 0
                if int(row[f"cost_{joint}_bits"], 0) != expected_cost:
                    raise ValueError(f"{path.name}: cost mismatch at repeat={repeat}, k={step}, slot={joint}")
            pending = int(row["start_to_done_ticks"])
            total = int(row["step_ticks"])
            if not 0 < pending <= total:
                raise ValueError(f"{path.name}: invalid timing at repeat={repeat}, k={step}")
            start_to_done.append(pending)
            full_step.append(total)
    if len(observed_steps) != repeats or any(steps != expected_steps for steps in observed_steps.values()):
        raise ValueError(f"{path.name}: expected {repeats} complete runs of {len(golden)} rows")
    return start_to_done, full_step


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for architecture in "BCD":
        parser.add_argument(f"--{architecture.lower()}", type=Path)
    parser.add_argument("--sweep-dir", type=Path, help="directory with B1.csv through D4.csv")
    parser.add_argument("--d8", type=Path, help="eight-joint D capture with three measured replays")
    parser.add_argument("--joints", type=int, choices=range(1, 5), default=4,
                        help="active joints when comparing three individual CSVs")
    parser.add_argument("--timer-hz", type=int, required=True)
    parser.add_argument("--samples", type=int, default=128)
    parser.add_argument("--repeats", type=int, help="expected replay count, defaults to 3 for D8 and 5 otherwise")
    parser.add_argument("--trace", type=Path, default=PROJECT / "traces" / "maxon_repeat.csv")
    args = parser.parse_args()
    files = [args.b, args.c, args.d]
    if args.d8 is not None:
        if any(files) or args.sweep_dir is not None:
            parser.error("Use --d8 by itself for the eight-joint capture.")
        cases = [("D8", 8, args.d8)]
    elif args.sweep_dir is not None:
        if any(files):
            parser.error("Use --sweep-dir or the three individual CSV arguments.")
        cases = [(arch, joints, args.sweep_dir / f"{arch}{joints}.csv")
                 for joints in range(1, 5) for arch in "BCD"]
    else:
        if not all(files):
            parser.error("Provide --b, --c, and --d, or use --sweep-dir.")
        cases = [(arch, args.joints, path) for arch, path in zip("BCD", files)]
    repeats = args.repeats if args.repeats is not None else (3 if args.d8 is not None else 5)
    if min(args.timer_hz, args.samples, repeats) < 1:
        parser.error("Timer frequency, sample count and repeat count must be positive.")
    to_us = 1_000_000 / args.timer_hz
    golden = {step: (index, cost) for step, _, index, cost in read_trace(args.trace, args.samples, 1)}
    if len(golden) != args.samples:
        parser.error("Trace contains fewer rows than requested.")
    print("| Architecture | Joints | Metric | Samples | Median (us) | P95 (us) | Max (us) | Over 31.25 us |")
    print("|---|---:|---|---:|---:|---:|---:|---:|")
    for architecture, joints, path in cases:
        values = load_timings(path, golden, repeats, joints)
        for label, ticks in zip(("START to DONE", "Full step"), values):
            ticks.sort()
            count = len(ticks)
            median = statistics.median(ticks) * to_us
            p95 = ticks[math.ceil(0.95 * count) - 1] * to_us
            maximum = ticks[-1] * to_us
            over = sum(value * 1_000_000_000 > PERIOD_NS * args.timer_hz for value in ticks)
            print(f"| {architecture} | {joints} | {label} | {count} | {median:.3f} | {p95:.3f} | {maximum:.3f} | {over} |")


if __name__ == "__main__":
    main()
