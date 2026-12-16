"""Run the controller testbenches and audit archived measurements without board access."""
import argparse
import csv
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ARTY = ROOT / "results/arty_z7_20"
OPT = ROOT / "report/final/optimization"
LOOP = ROOT / "results/pynq_z1/closed_loop_d8"


def run(*cmd):
    subprocess.run([str(x) for x in cmd], cwd=ROOT, check=True)


def python(*args):
    run(sys.executable, "-B", *args)


def verify_serial():
    text = (LOOP / "serial_output.txt").read_text(encoding="utf-8-sig")
    parts = re.split(r"=== (\d+) joint\(s\) ===", text)
    if parts[1::2] != list("12345678") or not text.strip().endswith("DONE"):
        raise ValueError("Incomplete serial output")
    row_format = (r"  (command delay|full loop):\s+avg ([\d.]+) us, max ([\d.]+)"
                  r" us, missed (\d+) of (\d+)")
    decoded = []
    for expected, block in enumerate(parts[2::2], 1):
        times = re.findall(row_format, block)
        if [t[0] for t in times] != ["command delay", "full loop"]:
            raise ValueError(f"Missing timing at N={expected}")
        quality = re.findall(r"^\s*(\d+)\s+([\d.]+) \|\s*([^|]+)\|\s*([\d.]+)\s+([\d.]+)", block, re.M)
        if [int(q[0]) for q in quality] != list(range(expected)):
            raise ValueError(f"Missing joint results at N={expected}")
        for joint, target, errors, before, after in quality:
            if (float(target) != 500 - 40 * int(joint) or len(errors.split()) != 3
                    or max(float(before), float(after)) > 20):
                raise ValueError(f"Unexpected tracking row at N={expected}, joint {joint}")
        for _, mean, peak, misses, count in times:
            if (int(count) != 9800 or float(peak) < float(mean)
                    or (int(misses) == 0) != (float(peak) <= 31.25)):
                raise ValueError(f"Inconsistent timing at N={expected}")
        decoded.append([str(expected), *times[0][1:4], *times[1][1:4]])
    with (LOOP / "timing.csv").open(newline="", encoding="utf-8") as f:
        published = list(csv.reader(f))[1:]
    if decoded != published:
        raise ValueError("Timing summary differs from serial output")
    print("PYNQ-Z1 serial summary checked for 8 sizes, 36 tracking rows and 78,400 timed steps.", flush=True)


def replay(work):
    compiler = os.environ.get("CXX", "g++")
    source = "hls/axi_lite/fcs_mpc.cpp"
    bench = "tests/tb_fcs_mpc_axi_lite.cpp"
    direct = "hls/fcs_mpc.cpp"
    multi = "tests/tb_fcs_mpc_multi4.cpp"
    replay_file = work / "golden.txt"
    with_cost = work / "golden_cost.txt"
    for file in (replay_file, with_cost):
        options = ["--replay-with-cost"] if file == with_cost else []
        python("scripts/check_trace.py", "traces/maxon_repeat.csv", "--replay-output", file, *options)
        if len(file.read_text().splitlines()) != 9601:
            raise ValueError("Expected 9,601 samples")
    variants = [
        ("single", direct, "tests/tb_fcs_mpc.cpp", "", [replay_file]),
        ("shared4", direct, multi, "", []),
        ("hybrid4", direct, multi, "FCS_MPC_MULTI_TOP=fcs_mpc_multi4_hybrid", []),
        ("B", source, bench, "FCS_MPC_AXI_LITE_REPLICATED", [with_cost]),
        ("C", source, bench, "FCS_MPC_AXI_LITE_SHARED", [with_cost]),
        ("D", source, bench, "", [with_cost]),
        ("D8", source, bench, "FCS_MPC_AXI_LITE_D8", [with_cost]),
    ]
    for name, kernel, tb, macro, params in variants:
        exe = work / (name + (".exe" if os.name == "nt" else ""))
        print("Testing", name, flush=True)
        run(compiler, "-O2", "-std=c++17", "-ffp-contract=off", "-Wno-unknown-pragmas",
            *(["-D" + macro] if macro else []), kernel, tb, "-o", exe)
        run(exe, *params)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data-only", action="store_true", help="skip the native C++ builds")
    args = parser.parse_args()
    verify_serial()
    python("-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py")
    python("scripts/check_trace.py", "traces/maxon_repeat.csv")
    samples = [ARTY / "d8/mixed/D8_mixed.csv"]
    for path in ["01_binding/D8-baseline", "01_binding/D8-fabric", "02_level3/reference", "02_level3/pair-ii2"]:
        samples.append(OPT / path / "board/samples.csv")
    for sample in samples:
        print("Checking", sample.relative_to(ROOT), flush=True)
        python(ARTY / "benchmark/mixed_joint_vectors.py", "audit-d8", sample, "--timer-hz", "325000000")
    python(OPT / "02_level3/compare.py", samples[-2].parent, samples[-1].parent)
    if not args.data_only:
        with tempfile.TemporaryDirectory(prefix="soc-check-") as directory:
            replay(Path(directory))
    print("All selected checks passed.")
