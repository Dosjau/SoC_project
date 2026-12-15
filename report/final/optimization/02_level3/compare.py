"""Compare paired on-board samples collected by the D8 capture harness."""
import argparse
import csv
import json
from pathlib import Path
import statistics


def load(folder):
    info = json.loads((folder / "measurement.json").read_text())
    with (folder / "samples.csv").open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    samples = {(int(r["repeat"]), int(r["trace_k"])): r for r in rows}
    if len(samples) != 320 or len(rows) != 320 or any(int(r["active_joints"]) != 8 for r in rows):
        raise ValueError(f"{folder} is not a full eight-joint replay")
    return info, samples


def summarize(samples, hz):
    result = {}
    for column in ("start_to_done_ticks", "step_ticks"):
        ticks = [int(r[column]) for r in samples.values()]
        result[column] = {"median_us": statistics.median(ticks) * 1e6 / hz,
                          "max_us": max(ticks) * 1e6 / hz}
    result["misses"] = sum(int(r["step_ticks"]) * 32000 > hz for r in samples.values())
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    initial, base = load(args.reference)
    current, pair = load(args.candidate)
    for field in ("elf_sha256", "maxon_sha256", "board_serial", "pl_mhz", "timer_hz"):
        if initial[field] != current[field]:
            raise ValueError(f"Different {field}")
    if base.keys() != pair.keys():
        raise ValueError("Frame identities differ")
    fields = ["packed_indices", "packed_indices_high", "retained_indices", "retained_indices_high"]
    fields += [f"cost_{i}_bits" for i in range(8)]
    for key in base:
        if any(int(base[key][f], 0) != int(pair[key][f], 0) for f in fields):
            raise ValueError(f"Different outputs at {key}")
    print(json.dumps({info["variant"]: summarize(rows, info["timer_hz"])
                      for info, rows in ((initial, base), (current, pair))}, indent=2))
