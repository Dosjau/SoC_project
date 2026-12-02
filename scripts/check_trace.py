#!/usr/bin/env python3
"""Check a v1 Simulink trace and report measured ranges for HLS inputs."""

import argparse
import csv
import math
import sys
from pathlib import Path


CORE_INPUTS = ("id", "iq", "ct", "st", "we", "we_ref")
REPLAY_INPUTS = ("id", "iq", "we", "we_ref", "ct", "st")
GATES = ("gg1", "gg2", "gg3", "gg4", "gg5", "gg6")
COLUMNS = ("k", "t", *CORE_INPUTS, "idx", *GATES)
OPTIONAL_COLUMNS = ("Is_A", "Is_B", "Is_C", "ang_enc", "spd_ref", "wm_syn_rpm",
                    "prev_idx", "cost")
SWITCH_STATES = ("000", "100", "110", "010", "011", "001", "101", "111")
SAMPLE_PERIOD = 1 / 32000


def check_trace(path, time_tolerance, replay_rows=None, replay_with_cost=False):
    ranges = {}
    previous_step = previous_time = previous_index = None
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.reader(stream, strict=True)
        header = next(reader, [])
        if len(set(header)) != len(header):
            raise ValueError("duplicate column names")
        missing = [column for column in COLUMNS if column not in header]
        if missing:
            raise ValueError(f"missing columns: {', '.join(missing)}")
        if replay_with_cost and "cost" not in header:
            raise ValueError("cost column is required for this replay")
        numeric_columns = (*COLUMNS, *(column for column in OPTIONAL_COLUMNS if column in header))
        for count, cells in enumerate(reader, 1):
            try:
                if len(cells) != len(header):
                    raise ValueError(f"expected {len(header)} cells, got {len(cells)}")
                row = dict(zip(header, cells))
                values = {column: float(row[column]) for column in numeric_columns}
                if not all(map(math.isfinite, values.values())):
                    raise ValueError("nonfinite numeric value")

                step, time, index = values["k"], values["t"], values["idx"]
                if not step.is_integer() or step < 0:
                    raise ValueError("k must be a nonnegative integer")
                if previous_step is not None and step != previous_step + 1:
                    raise ValueError("k must advance by one")
                if previous_time is not None and not math.isclose(
                    time - previous_time, SAMPLE_PERIOD, rel_tol=0, abs_tol=time_tolerance
                ):
                    raise ValueError("t does not advance by the 32 kHz control period")
                if not index.is_integer() or not 1 <= index <= 8:
                    raise ValueError("idx must be an integer in [1, 8]")
                if "prev_idx" in values:
                    prior = values["prev_idx"]
                    if not prior.is_integer() or not 1 <= prior <= 8:
                        raise ValueError("prev_idx must be an integer in [1, 8]")
                    if previous_index is not None and prior != previous_index:
                        raise ValueError("prev_idx does not match the previous row's idx")
                    if previous_index is None and replay_rows is not None and prior != 1:
                        raise ValueError("replay requires the first prev_idx to be 1")
                if "cost" in values and values["cost"] < 0:
                    raise ValueError("cost must be nonnegative")

                upper = tuple(map(int, SWITCH_STATES[int(index) - 1]))
                expected_gates = tuple(bit for leg in upper for bit in (leg, 1 - leg))
                if tuple(values[gate] for gate in GATES) != expected_gates:
                    raise ValueError(f"gg1..gg6 do not match switching index {int(index)}")
            except ValueError as exc:
                raise ValueError(f"line {reader.line_num}: {exc}") from exc

            for name in CORE_INPUTS:
                value = values[name]
                low, high = ranges.get(name, (value, value))
                ranges[name] = min(low, value), max(high, value)
            if replay_rows is not None:
                data = [str(int(step)), *(format(values[name], ".17g") for name in REPLAY_INPUTS)]
                data.append(str(int(index)))
                if replay_with_cost:
                    data.append(format(values["cost"], ".17g"))
                replay_rows.append(" ".join(data))
            previous_step, previous_time, previous_index = step, time, index

    if not ranges:
        raise ValueError("trace contains no data rows")
    return count, ranges


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("traces", type=Path, nargs="+")
    parser.add_argument("--replay-output", type=Path, help="write one validated trace for C-sim")
    parser.add_argument("--replay-with-cost", action="store_true", help="append float cost to each replay row")
    parser.add_argument(
        "--time-tolerance", type=float, default=5e-7,
        help="absolute tolerance in seconds for rounding of t (default: 5e-7)",
    )
    args = parser.parse_args()
    if not 0 <= args.time_tolerance < SAMPLE_PERIOD:
        parser.error("--time-tolerance must be nonnegative and less than one control period")
    if args.replay_output:
        if len(args.traces) != 1:
            parser.error("--replay-output requires exactly one trace")
        if args.replay_output.resolve() == args.traces[0].resolve():
            parser.error("--replay-output must differ from the input trace")

    if args.replay_with_cost and not args.replay_output:
        parser.error("--replay-with-cost requires --replay-output")

    status = 0
    for path in args.traces:
        replay_rows = [] if args.replay_output else None
        try:
            count, ranges = check_trace(path, args.time_tolerance, replay_rows, args.replay_with_cost)
            if args.replay_output:
                args.replay_output.write_text(
                    "\n".join(replay_rows) + "\n", encoding="ascii"
                )
        except (OSError, ValueError, csv.Error) as exc:
            print(f"{path}: {exc}", file=sys.stderr)
            status = 1
            continue
        print(f"{path}: {count} rows")
        for name, (low, high) in ranges.items():
            print(f"  {name:6s} [{low:.9g}, {high:.9g}]")
    return status


if __name__ == "__main__":
    sys.exit(main())
