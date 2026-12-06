#!/usr/bin/env python3
"""Generate or audit a four-slot Arty replay with independent Maxon windows."""

import argparse
import csv
import math
import statistics
import struct
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(PROJECT / "pynq"))
from replay import PERIOD_NS, float_bits, nominal_coefficients, read_trace

WINDOWS = (0, 1000, 2500, 6000)
FRAMES = 128
D8_WINDOWS = (0, 1000, 2500, 4500, 6000, 6500, 7500, 8000)
D8_FRAMES = 64
D8_REPEATS = 5


def pack_indices(indices):
    return int.from_bytes(bytes(indices), "little")


def fixture(trace, windows=WINDOWS, frames=FRAMES):
    samples = {k: (sample, index, cost) for k, sample, index, cost in read_trace(trace, 0, 1)}
    seeds = [1 if start == 0 else samples[start - 1][1] for start in windows]
    if len(windows) == 4 and len(set(seeds)) != 4:
        raise ValueError("the four windows must start from distinct switching indices")
    joints = len(windows)
    vectors = []
    for frame in range(frames):
        steps = tuple(start + frame for start in windows)
        received = [samples[k] for k in steps]
        inputs = struct.unpack(f"<{6 * joints}I", b"".join(row[0] for row in received))
        if len({row[0] for row in received}) != joints:
            raise ValueError(f"expected {joints} distinct inputs at frame {frame}")
        indices = pack_indices(row[1] for row in received)
        costs = tuple(row[2] for row in received)
        vectors.append((steps, indices, costs, inputs))
    return pack_indices(seeds), vectors


def hex_words(values):
    return tuple(f"0x{value:08x}" for value in values)


def generate(path, seeds, vectors):
    params, weights = nominal_coefficients()
    with path.open("w", encoding="ascii", newline="\n") as file:
        print(*hex_words(map(float_bits, params)), file=file)
        print(*hex_words(map(float_bits, weights)), file=file)
        print(*hex_words((seeds,)), file=file)
        for steps, indices, costs, inputs in vectors:
            print(*steps, *hex_words((indices, *costs, *inputs)), file=file)


def audit(log, output, seeds, vectors):
    trace = []
    reset = []
    complete = False
    with log.open(encoding="utf-8-sig", errors="replace") as file:
        for line in file:
            if line.startswith("RESET,"):
                reset.append(tuple(int(word, 0) for word in line.strip().split(",")[1:]))
            if line.startswith("FRAME,"):
                trace.append(tuple(int(word, 0) for word in line.strip().split(",")[1:]))
            if line.strip() == f"ARTY_MIXED_COMPLETE {FRAMES}":
                complete = True
    if not complete or reset != [(seeds, 0, 0, 0, 0)] or len(trace) != len(vectors):
        raise ValueError(f"{log.name}: missing reset, frames or completion marker")

    for frame, (actual, (steps, indices, costs, _)) in enumerate(zip(trace, vectors)):
        if actual != (frame, *steps, indices, *costs, indices, 0, 0, 0, 0):
            raise ValueError(f"{log.name}: golden trace or retained state mismatch at frame {frame}")

    with output.open("w", encoding="ascii", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(("frame", *(f"k_{slot}" for slot in range(4)), "packed_indices",
                         *(f"cost_{slot}_bits" for slot in range(4)), "retained_indices",
                         *(f"tie_cost_{slot}_bits" for slot in range(4))))
        for row in trace:
            writer.writerow((*row[:5], *hex_words(row[5:])))
    distinct = sum(len(set(row[5].to_bytes(4, "little"))) == 4 for row in trace)
    print(f"{log.name}: {FRAMES * 4} golden outputs, {FRAMES * 4} retained-index checks, "
          f"{distinct} frames with four distinct indices")


def generate_d8_header(path, seeds, vectors):
    def c_words(words):
        return "{ " + ", ".join(word + "u" for word in hex_words(words)) + " }"

    params, weights = nominal_coefficients()
    with path.open("w", encoding="ascii", newline="\n") as file:
        print(f"static const uint32_t parameters[8] = {c_words(map(float_bits, params))};", file=file)
        print(f"static const uint32_t weights[5] = {c_words(map(float_bits, weights))};", file=file)
        print(f"static const uint32_t seeds[2] = {c_words((seeds & 0xFFFFFFFF, seeds >> 32))};", file=file)
        print("static const struct Vector vectors[] = {", file=file)
        for _, indices, costs, inputs in vectors:
            joint_inputs = ", ".join(c_words(inputs[i:i + 6]) for i in range(0, len(inputs), 6))
            expected_indices = c_words((indices & 0xFFFFFFFF, indices >> 32))
            print(f"    {{ {{ {joint_inputs} }}, {expected_indices}, {c_words(costs)} }},", file=file)
        print("};", file=file)


def audit_d8(csv_file, vectors, timer_hz):
    with csv_file.open(newline="", encoding="utf-8-sig") as file:
        rows = list(csv.DictReader(file))
    expected_count = D8_REPEATS * len(vectors)
    if len(rows) != expected_count:
        raise ValueError(f"expected {expected_count} measured frames")
    start_ticks, total_ticks = [], []
    for i, row in enumerate(rows):
        repeat, frame = divmod(i, len(vectors))
        _, index, costs, _ = vectors[frame]
        low, high = index & 0xFFFFFFFF, index >> 32
        if (int(row["repeat"]), int(row["trace_k"]), int(row["active_joints"])) != (repeat + 1, frame, 8):
            raise ValueError(f"unexpected repeat or frame at row {i}")
        observed_indices = tuple(int(row[key], 0) for key in ("packed_indices", "packed_indices_high"))
        retained = tuple(int(row[key], 0) for key in ("retained_indices", "retained_indices_high"))
        if observed_indices != (low, high) or retained != (low, high):
            raise ValueError(f"output index or retained state mismatch at repeat={repeat + 1}, frame={frame}")
        if tuple(int(row[f"cost_{slot}_bits"], 0) for slot in range(8)) != costs:
            raise ValueError(f"cost mismatch at repeat={repeat + 1}, frame={frame}")
        start, full = int(row["start_to_done_ticks"]), int(row["step_ticks"])
        if not 0 < start <= full:
            raise ValueError(f"invalid timing at repeat={repeat + 1}, frame={frame}")
        start_ticks.append(start)
        total_ticks.append(full)

    print(f"{expected_count * 8} golden outputs and {expected_count * 8} retained-index checks passed.")
    print("| Metric | Samples | Median (us) | P95 (us) | Max (us) | Over 31.25 us |")
    print("|---|---:|---:|---:|---:|---:|")
    for label, ticks in (("START to DONE", start_ticks), ("Full step", total_ticks)):
        ticks.sort()
        to_us = 1_000_000 / timer_hz
        over = sum(value * 1_000_000_000 > PERIOD_NS * timer_hz for value in ticks)
        print(f"| {label} | {len(ticks)} | {statistics.median(ticks) * to_us:.3f} | "
              f"{ticks[math.ceil(0.95 * len(ticks)) - 1] * to_us:.3f} | {ticks[-1] * to_us:.3f} | {over} |")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--trace", type=Path, default=PROJECT / "traces" / "maxon_repeat.csv")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("generate").add_argument("vectors", type=Path)
    check = commands.add_parser("audit")
    check.add_argument("log", type=Path)
    check.add_argument("csv", type=Path)
    commands.add_parser("generate-d8-header").add_argument("header", type=Path)
    d8_check = commands.add_parser("audit-d8")
    d8_check.add_argument("csv", type=Path)
    d8_check.add_argument("--timer-hz", type=int, required=True)
    args = parser.parse_args()
    if args.command in ("generate-d8-header", "audit-d8"):
        seeds, vectors = fixture(args.trace, D8_WINDOWS, D8_FRAMES)
    else:
        seeds, vectors = fixture(args.trace)
    if args.command == "generate":
        generate(args.vectors, seeds, vectors)
    elif args.command == "audit":
        audit(args.log, args.csv, seeds, vectors)
    elif args.command == "generate-d8-header":
        generate_d8_header(args.header, seeds, vectors)
    else:
        if args.timer_hz <= 0:
            parser.error("--timer-hz must be positive")
        audit_d8(args.csv, vectors, args.timer_hz)


if __name__ == "__main__":
    main()
