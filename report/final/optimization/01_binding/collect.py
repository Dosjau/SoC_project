"""Archive build evidence and compare the routed reports with verified board captures."""
import argparse
import csv
import json
from pathlib import Path
import re
import shutil


def resource(report, name):
    match = re.search(r"^\|\s*" + name + r"\*?\s*\|\s*(\d+)\s*\|", report, re.M)
    if not match:
        raise ValueError(f"Missing utilization field {name}")
    return int(match[1])


def collect(variant, build, out):
    target = out / f"D8-{variant}"
    target.mkdir(exist_ok=True, parents=True)
    hls = build / "p/solution1"
    artifacts = [build / "hls.tcl", build / "variant.json", hls / "csim/report/fcs_mpc_csim.log",
                 hls / "syn/report/fcs_mpc_csynth.rpt", hls / "impl/export.zip",
                 hls / "impl/ip/drivers/fcs_mpc_v1_0/src/xfcs_mpc_hw.h"]
    for path in artifacts:
        shutil.copy2(path, target)
    bindings = sorted(p.name for p in (hls / "syn/verilog").glob("*.v") if
                      re.match(r"fcs_mpc_f(add|mul|sub)", p.name))
    (target / "rtl_operators.txt").write_text("\n".join(bindings) + "\n")
    post_opt = build / "post_opt_utilization.rpt"
    row = {"variant": f"D8-{variant}"}
    if post_opt.is_file():
        shutil.copy2(post_opt, target)
        report = post_opt.read_text()
        row.update(opt_lut=resource(report, "Slice LUTs"), opt_dsp=resource(report, "DSPs"))
    overlay = build / "overlay"
    if not (overlay / "timing_routed.rpt").is_file():
        log_path = build / "v/v.runs/impl_1/runme.log"
        log = log_path.read_text(encoding="utf-8", errors="replace")
        if "DSP48E1 over-utilized" not in log or "Placer not run" not in log:
            raise ValueError("Unclassified implementation failure")
        shutil.copy2(log_path, target / "implementation_failure.log")
        drc = build / "v/v.runs/impl_1/fcs_arty_d8_wrapper_drc_opted.rpt"
        shutil.copy2(drc, target)
        row["implementation"] = "DRC: 228 DSP48E1 required, 220 available"
        return row
    for path in overlay.iterdir():
        if path.suffix in (".hwh", ".rpt", ".bit"):
            shutil.copy2(path, target)
    report = (target / "utilization_routed.rpt").read_text()
    timing = (target / "timing_routed.rpt").read_text()
    fields = re.search(r"^\s*WNS\(ns\).*\n[ -]+\n([^\n]+)", timing, re.M)
    setup, hold = (float(fields[1].split()[i]) for i in (0, 4))
    row.update(implementation="routed", routed_lut=resource(report, "Slice LUTs"),
               routed_dsp=resource(report, "DSPs"), routed_ff=resource(report, "Slice Registers"),
               wns_ns=setup, whs_ns=hold)
    measure = json.loads((target / "board/measurement.json").read_text())
    for field in ("max_step_us", "median_step_us", "max_start_to_done_us", "frames",
                  "deadline_misses", "exact_joint_outputs", "retained_indices"):
        row[field] = measure[field]
    return row


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for k in ("baseline", "maxDSP", "fabric", "output"):
        parser.add_argument(k, type=Path)
    args = parser.parse_args()
    rows = [collect(k, getattr(args, k), args.output) for k in ("baseline", "maxDSP", "fabric")]
    fields = list(dict.fromkeys(k for row in rows for k in row))
    with (args.output / "comparison.csv").open("w", newline="") as out:
        writer = csv.DictWriter(out, fields)
        writer.writeheader()
        writer.writerows(rows)
    print(json.dumps(rows, indent=2))
