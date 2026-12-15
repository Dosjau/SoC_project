"""Summarize only stages for which the experiment recorded actual reports."""
import csv
import re
import statistics
from pathlib import Path


def resource(report, name):
    return int(re.search(r"^\|\s*" + name + r"\*?\s*\|\s*(\d+)", report, re.M)[1])


def read_variant(folder):
    loop = (folder / "run_job_0_Pipeline_LEVEL3_csynth.rpt").read_text()
    fields = re.search(r"\|- LEVEL3\s*\|([^\n]+)", loop)[1].split("|")
    top = (folder / "fcs_mpc_csynth.rpt").read_text()
    cycles = re.search(r"^    \|\s*1\|\s*(\d+)\|", top, re.M)[1]
    routed = (folder / "utilization_routed.rpt").exists()
    report = (folder / ("utilization_routed.rpt" if routed else "pair_postopt.rpt")).read_text()
    result = dict(variant=folder.name, hls_level3_cycles=int(fields[1]), hls_achieved_ii=int(fields[3]),
                  hls_trip_count=int(fields[5]), hls_top_cycles=int(cycles),
                  stage="post-route" if routed else "post-opt, placement failed",
                  dsp=resource(report, "DSPs"), lut=resource(report, "Slice LUTs"))
    if not routed:
        return result
    timing = (folder / "timing_routed.rpt").read_text()
    slack = re.search(r"^\s*WNS\(ns\).*\n[ -]+\n([^\n]+)", timing, re.M)[1].split()
    result.update(setup_slack_ns=slack[0], hold_slack_ns=slack[4])
    with (folder / "board/samples.csv").open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    for label, key in [("kernel", "start_to_done_ticks"), ("full_step", "step_ticks")]:
        ticks = [int(r[key]) for r in rows]
        result[label + "_median_us"] = statistics.median(ticks) / 325
        result[label + "_max_us"] = max(ticks) / 325
    result["steps_in_deadline"] = sum(int(r["step_ticks"]) * 32000 <= 325000000 for r in rows)
    result["frames"] = len(rows)
    return result


if __name__ == "__main__":
    root = Path(__file__).resolve().parent
    rows = [read_variant(root / name) for name in ("reference", "pair-ii1", "pair-ii2")]
    with (root / "comparison.csv").open("w", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=list(dict.fromkeys(k for row in rows for k in row)))
        writer.writeheader()
        writer.writerows(rows)
