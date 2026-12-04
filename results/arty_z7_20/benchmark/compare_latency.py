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


def load_timings(path, golden, repeats):
    observed_steps = {}
    start_to_done = []
    full_step = []
    expected_steps = list(golden)
    with path.open(newline="", encoding="utf-8-sig") as file:
        for row in csv.DictReader(file):
            repeat = int(row["repeat"])
            step = int(row["trace_k"])
            seen = observed_steps.setdefault(repeat, [])
            if len(seen) == len(expected_steps) or step != expected_steps[len(seen)]:
                raise ValueError(f"{path.name}: unexpected row order at repeat={repeat}, k={step}")
            seen.append(step)
            index, cost = golden[step]
            packed = int(row["packed_indices"], 0)
            if packed != index * 0x01010101:
                raise ValueError(f"{path.name}: switching index mismatch at repeat={repeat}, k={step}")
            for joint in range(4):
                if int(row[f"cost_{joint}_bits"], 0) != cost:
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
        parser.add_argument(f"--{architecture.lower()}", type=Path, required=True)
    parser.add_argument("--timer-hz", type=int, required=True)
    parser.add_argument("--samples", type=int, default=128)
    parser.add_argument("--repeats", type=int, default=5)
    parser.add_argument("--trace", type=Path, default=PROJECT / "traces" / "maxon_repeat.csv")
    args = parser.parse_args()
    if min(args.timer_hz, args.samples, args.repeats) < 1:
        parser.error("Timer frequency, sample count and repeat count must be positive.")
    to_us = 1_000_000 / args.timer_hz
    golden = {step: (index, cost) for step, _, index, cost in read_trace(args.trace, args.samples, 4)}
    if len(golden) != args.samples:
        parser.error("Trace contains fewer rows than requested.")
    print("| Architecture | Metric | N | Median (us) | P95 (us) | Max (us) | Over 31.25 us |")
    print("|---|---|---:|---:|---:|---:|---:|")
    for architecture in "BCD":
        values = load_timings(getattr(args, architecture.lower()), golden, args.repeats)
        for label, ticks in zip(("START to DONE", "Full step"), values):
            ticks.sort()
            count = len(ticks)
            median = statistics.median(ticks) * to_us
            p95 = ticks[math.ceil(0.95 * count) - 1] * to_us
            maximum = ticks[-1] * to_us
            over = sum(value * 1_000_000_000 > PERIOD_NS * args.timer_hz for value in ticks)
            print(f"| {architecture} | {label} | {count} | {median:.3f} | {p95:.3f} | {maximum:.3f} | {over} |")


if __name__ == "__main__":
    main()
