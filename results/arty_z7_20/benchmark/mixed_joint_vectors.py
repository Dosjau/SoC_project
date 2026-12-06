#!/usr/bin/env python3
"""Generate or audit a four-slot Arty replay with independent Maxon windows."""

import argparse
import csv
import struct
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(PROJECT / "pynq"))
from replay import float_bits, nominal_coefficients, read_trace

WINDOWS = (0, 1000, 2500, 6000)
FRAMES = 128


def pack_indices(indices):
    return int.from_bytes(bytes(indices), "little")


def fixture(trace):
    samples = {k: (sample, index, cost) for k, sample, index, cost in read_trace(trace, 0, 1)}
    seeds = pack_indices(1 if start == 0 else samples[start - 1][1] for start in WINDOWS)
    if len(set(seeds.to_bytes(4, "little"))) != 4:
        raise ValueError("the four windows must start from distinct switching indices")
    vectors = []
    for frame in range(FRAMES):
        steps = tuple(start + frame for start in WINDOWS)
        received = [samples[k] for k in steps]
        inputs = struct.unpack("<24I", b"".join(row[0] for row in received))
        if len({row[0] for row in received}) != 4:
            raise ValueError(f"expected four distinct inputs at frame {frame}")
        indices = pack_indices(row[1] for row in received)
        costs = tuple(row[2] for row in received)
        vectors.append((steps, indices, costs, inputs))
    return seeds, vectors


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--trace", type=Path, default=PROJECT / "traces" / "maxon_repeat.csv")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("generate").add_argument("vectors", type=Path)
    check = commands.add_parser("audit")
    check.add_argument("log", type=Path)
    check.add_argument("csv", type=Path)
    args = parser.parse_args()
    seeds, vectors = fixture(args.trace)
    if args.command == "generate":
        generate(args.vectors, seeds, vectors)
    else:
        audit(args.log, args.csv, seeds, vectors)


if __name__ == "__main__":
    main()
