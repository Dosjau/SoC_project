"""Use the project's original eight-slot Maxon harness, then independently audit its CSV."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import statistics
import struct
import subprocess
import sys


def execute(command, cwd, destination, sentinel=None):
    with destination.open("w", encoding="utf-8") as output:
        subprocess.run(command, cwd=cwd, stdout=output, stderr=subprocess.STDOUT, check=True)
    if sentinel and sentinel not in destination.read_text(encoding="utf-8", errors="replace"):
        raise RuntimeError(f"Missing {sentinel} in {destination}")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def capture(args):
    source = args.repo.resolve()
    bench = source / "results/arty_z7_20/benchmark"
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=False)
    elf = args.elf.resolve()
    bit = args.bit.resolve()
    shutil.copy2(elf, work / "benchmark.elf")
    script = (bench / "capture.tcl").read_text(encoding="utf-8")
    marker = "    connect\n"
    if script.count(marker) != 1:
        raise ValueError("Unexpected capture script")
    # XSDB can enumerate CPU names before cable metadata has propagated.
    ready = """    set deadline [expr {[clock milliseconds] + 12000}]
    set f [format {name == "ARM Cortex-A9 MPCore #1" && jtag_cable_product == "Arty Z7" && jtag_cable_serial == "%s"} $serial]
    while {![llength [targets -target-properties -filter $f]] && [clock milliseconds] < $deadline} {after 250}
"""
    (work / "capture.tcl").write_text(script.replace(marker, marker + ready))
    execute([str(args.xsdb), "capture.tcl", bit.as_posix(), args.serial, "8", "mixed"],
            work, out / "capture.log", "BENCH_CAPTURE_COMPLETE")
    capture_log = (out / "capture.log").read_text()
    if "BENCH_STATUS 0" not in capture_log or "OCM restored byte for byte 0x00000001" not in capture_log:
        raise ValueError("Functional status or OCM restoration failed")
    raw = out / "results.bin"
    shutil.copy2(work / "results.bin", raw)
    header = struct.unpack_from("<18I", raw.read_bytes())
    if header[12:17] != (0x0001a008, 0x1f000200, 0x00200500, 1, 1):
        raise ValueError(f"Unexpected ARM/PL/global timer configuration: {header[12:17]}")
    sample_file = out / "samples.csv"
    execute([sys.executable, "-B", str(bench / "decode_capture.py"), str(raw), str(sample_file),
             "--joints", "8"], work, out / "decode.log")
    execute([sys.executable, "-B", str(bench / "mixed_joint_vectors.py"), "--trace",
             str(source / "traces/maxon_repeat.csv"), "audit-d8", str(sample_file), "--timer-hz",
             "325000000"], work, out / "audit.log", "2560 golden outputs and 2560 retained-index checks passed.")
    with sample_file.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    if len(rows) != 320:
        raise ValueError(f"Expected 320 measured frames, got {len(rows)}")
    ticks = [int(row["step_ticks"]) for row in rows]
    kernel = [int(row["start_to_done_ticks"]) for row in rows]
    result = {
        "variant": args.name, "bit_sha256": digest(bit), "elf_sha256": digest(elf),
        "maxon_sha256": digest(source / "traces/maxon_repeat.csv"),
        "board_serial": args.serial, "pl_mhz": 100, "timer_hz": 325000000,
        "frames": len(rows), "exact_joint_outputs": len(rows) * 8,
        "retained_indices": len(rows) * 8, "max_step_ticks": max(ticks),
        "max_step_us": max(ticks) / 325, "median_step_us": statistics.median(ticks) / 325,
        "max_start_to_done_us": max(kernel) / 325,
        "deadline_misses": sum(t * 4 > 125 * 325 for t in ticks)
    }
    (out / "measurement.json").write_text(json.dumps(result, indent=2))
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("repo", "bit", "elf", "work", "output"):
        parser.add_argument(arg, type=Path)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--xsdb", type=Path, default=Path("C:/Xilinx/Vitis/2022.1/bin/xsdb.bat"))
    capture(parser.parse_args())
