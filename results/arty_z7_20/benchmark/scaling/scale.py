#!/usr/bin/env python3
"""Generate bit-exact Maxon vectors and decode ARM and FPGA scaling runs."""

import argparse
import csv
import struct
import sys
from pathlib import Path
from statistics import median

KNOWN_WINDOWS = (0, 1000, 2500, 4500, 6000, 6500, 7500, 8000)
WINDOWS = KNOWN_WINDOWS + tuple(k for k in range(250, 9000, 350) if k not in KNOWN_WINDOWS)[:24]
COUNTS = len(WINDOWS)
FRAMES = 8
PASSES = 6
SLOTS = 8
TIMER_HZ = 325_000_000
PERIOD_NS = 31_250
HEADER = struct.Struct("<16I")
ROW = struct.Struct("<3I")


def c_words(values, fmt):
    return "{ " + ", ".join(format(value, fmt) for value in values) + " }"


def generate(trace, output):
    project = Path(__file__).resolve().parents[4]
    sys.path.insert(0, str(project / "pynq"))
    from replay import float_bits, nominal_coefficients, read_trace

    if trace is None:
        trace = project / "traces" / "maxon_repeat.csv"
    samples = {k: (inputs, index, cost) for k, inputs, index, cost in read_trace(trace, 0, 1)}
    params, weights = nominal_coefficients()
    seeds = [1 if start == 0 else samples[start - 1][1] for start in WINDOWS]
    with output.open("w", encoding="ascii", newline="\n") as out:
        print("/* Maxon start rows: " + ", ".join(map(str, WINDOWS)) + " */", file=out)
        for name, values in (("parameter_bits", params), ("weight_bits", weights)):
            print(f"static const uint32_t {name}[] = {c_words(map(float_bits, values), '#010x')};", file=out)
        print(f"static const unsigned char seeds[] = {c_words(seeds, 'd')};", file=out)
        print("static const Frame frames[] = {", file=out)
        for k in range(FRAMES):
            rows = [samples[start + k] for start in WINDOWS]
            if len({row[0] for row in rows}) != COUNTS:
                raise ValueError(f"frame {k}: unexpected duplicate inputs")
            inputs = ", ".join(c_words(struct.unpack("<6I", packed), "#010x") for packed, _, _ in rows)
            indices = c_words((index for _, index, _ in rows), "d")
            costs = c_words((cost for _, _, cost in rows), "#010x")
            print(f"    {{ {{ {inputs} }}, {indices}, {costs} }},", file=out)
        print("};", file=out)


def over_deadline(ticks, timer_hz):
    return ticks * 1_000_000_000 > PERIOD_NS * timer_hz


def decode(capture, output, summary, platform):
    data = capture.read_bytes()
    expected_size = HEADER.size + COUNTS * PASSES * FRAMES * ROW.size
    if len(data) != expected_size:
        raise ValueError(f"expected {expected_size} bytes, got {len(data)}")
    (magic, status, counts, frames, passes, checked, pll, arm, pl, timer, mode, sctlr,
     joint_count, pass_no, frame, slot) = HEADER.unpack_from(data)
    if magic != 0x4D504342:
        raise ValueError("benchmark completion marker is missing")
    if status:
        errors = {1: "configuration or clocks", 2: "FPGA idle or DONE timeout",
                  3: "ARM golden mismatch", 4: "FPGA golden mismatch"}
        detail = errors.get(status, "unknown failure")
        raise ValueError(f"{detail} at n={joint_count} pass={pass_no} frame={frame} slot={slot}")
    expected_outputs = sum(range(1, COUNTS + 1)) * PASSES * FRAMES
    if (counts, frames, passes, checked) != (COUNTS, FRAMES, PASSES, expected_outputs):
        raise ValueError("incomplete joint sweep or golden validation")
    arm_only = platform == "arm-linux"
    if arm_only or platform == "pynq-linux":
        timer_hz = 1_000_000_000
        if (pll, arm, pl, timer, mode, sctlr) != (0, 0, 0, timer_hz, int(arm_only), 0):
            raise ValueError(f"expected a {platform} capture using CLOCK_MONOTONIC_RAW")
    else:
        timer_hz = TIMER_HZ
        if ((pll & 0x0007f011, arm & 0x00003f30, pl & 0x03f03f30, timer & 0x0000ff01, mode & 1,
             sctlr & 0x10001005) != (0x0001a000, 0x200, 0x00200500, 1, 1, 0x1005)):
            raise ValueError("unexpected Arty clock, timer or cache configuration")

    raw = []
    summary_rows = []
    for count in range(1, COUNTS + 1):
        start = HEADER.size + (count - 1) * PASSES * FRAMES * ROW.size
        records = tuple(ROW.iter_unpack(data[start:start + PASSES * FRAMES * ROW.size]))
        for seq, (arm_ticks, pl_ticks, full_ticks) in enumerate(records):
            valid_fpga = pl_ticks == full_ticks == 0 if arm_only else 0 < pl_ticks <= full_ticks
            if arm_ticks <= 0 or not valid_fpga:
                raise ValueError(f"invalid timer data for {count} joints, sample {seq}")
            repeat, frame = divmod(seq, FRAMES)
            if arm_only:
                raw.append((count, repeat + 1, frame, arm_ticks, us(arm_ticks, timer_hz)))
            else:
                raw.append((count, repeat + 1, frame, arm_ticks, pl_ticks, full_ticks))
        arm_steps, pl_steps, round_trips = zip(*records)
        arms = median(arm_steps)
        arm_misses = sum(over_deadline(ticks, timer_hz) for ticks in arm_steps)
        if arm_only:
            p95 = sorted(arm_steps)[(95 * len(arm_steps) + 99) // 100 - 1]
            summary_rows.append((count, len(arm_steps), us(min(arm_steps), timer_hz), us(arms, timer_hz),
                                 us(p95, timer_hz), us(max(arm_steps), timer_hz), arm_misses))
            continue
        fpga = median(round_trips)
        summary_rows.append((count, (count + SLOTS - 1) // SLOTS,
                             us(arms, timer_hz), us(max(arm_steps), timer_hz),
                             us(median(pl_steps), timer_hz), us(fpga, timer_hz), us(max(round_trips), timer_hz),
                             arm_misses, sum(over_deadline(ticks, timer_hz) for ticks in round_trips),
                             f"{arms / fpga:.3f}",
                             "FPGA" if fpga < arms else "ARM" if arms < fpga else "equal"))

    if arm_only:
        raw_columns = ("joints", "repeat", "frame", "arm_ns", "arm_us")
        summary_columns = ("joints", "samples", "arm_min_us", "arm_median_us", "arm_p95_us",
                           "arm_max_us", "arm_over_31_25")
    else:
        raw_columns = ("joints", "repeat", "frame", "arm_ticks", "start_to_done_ticks", "fpga_round_trip_ticks")
        summary_columns = ("joints", "fpga_calls", "arm_median_us", "arm_max_us", "start_to_done_median_us",
                           "fpga_round_trip_median_us", "fpga_round_trip_max_us", "arm_over_31_25",
                           "fpga_over_31_25", "median_arm_over_fpga", "faster_median")
    for path, headings, rows in ((output, raw_columns, raw), (summary, summary_columns, summary_rows)):
        with path.open("w", encoding="ascii", newline="") as out:
            writer = csv.writer(out)
            writer.writerow(headings)
            writer.writerows(rows)
    if arm_only:
        print(f"{checked} golden joint outputs checked.")
        print(f"ARM counts with zero deadline misses: {[row[0] for row in summary_rows if row[-1] == 0]}")
        return
    deadline_passes = [row[0] for row in summary_rows if row[8] == 0]
    arm_faster = [row[0] for row in summary_rows if row[-1] == "ARM"]
    print(f"{checked} golden joint outputs checked per implementation.")
    print(f"FPGA counts with zero misses: {deadline_passes}")
    print(f"Counts where ARM kernel median beats the full FPGA round trip: {arm_faster}")


def us(tick_count, timer_hz):
    return f"{tick_count * 1_000_000 / timer_hz:.3f}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    generator = commands.add_parser("generate")
    generator.add_argument("output", type=Path)
    generator.add_argument("--trace", type=Path)
    decoder = commands.add_parser("decode")
    decoder.add_argument("capture", type=Path)
    decoder.add_argument("output", type=Path)
    decoder.add_argument("summary", type=Path)
    decoder.add_argument("--platform", choices=("arty-bare-metal", "pynq-linux", "arm-linux"),
                         default="arty-bare-metal")
    args = parser.parse_args()
    if args.command == "generate":
        generate(args.trace, args.output)
    else:
        decode(args.capture, args.output, args.summary, args.platform)


if __name__ == "__main__":
    main()
