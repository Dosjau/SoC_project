#!/usr/bin/env python3
"""Rebuild the 32-bit Linux benchmark from the team's CPU kernel."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

KIT = Path(__file__).resolve().parent
REPO_KERNEL = KIT / "../../../../hls/axi_lite"


def build(kernel, compiler, output, native):
    with tempfile.TemporaryDirectory(prefix="arm-capacity-") as tmp:
        work = Path(tmp)
        shutil.copyfile(kernel / "fcs_mpc.cpp", work / "fcs_mpc.cpp")
        header = (kernel / "fcs_mpc.h").read_text(encoding="ascii")
        old = "constexpr int MAX_JOINTS = 4;"
        if header.count(old) != 1:
            raise ValueError("Unexpected CPU capacity declaration in fcs_mpc.h")
        (work / "fcs_mpc.h").write_text(header.replace(old, "constexpr int MAX_JOINTS = 5461;"), encoding="ascii")
        shutil.copyfile(KIT / "arm_capacity.cpp", work / "arm_capacity.cpp")
        flags = ["-O2", "-std=c++14", "-ffp-contract=off", "-Wall", "-Wextra", "-Wno-unknown-pragmas", "-Wno-unused-label"]
        if not native:
            flags.extend(["-static", "-mcpu=cortex-a9", "-marm", "-mfpu=neon", "-mfloat-abi=hard"])
        subprocess.run([compiler, *flags, "fcs_mpc.cpp", "arm_capacity.cpp", "-o", "benchmark"], cwd=work, check=True)
        shutil.copy2(work / "benchmark", output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--kernel", type=Path, default=KIT / "kernel" if (KIT / "kernel").is_dir() else REPO_KERNEL)
    parser.add_argument("--compiler", default=os.environ.get("CXX", "arm-linux-gnueabihf-g++"))
    parser.add_argument("--output", type=Path, default=KIT / "arm_capacity")
    parser.add_argument("--native", action="store_true", help="Linux host correctness check only")
    args = parser.parse_args()
    build(args.kernel, args.compiler, args.output, args.native)
