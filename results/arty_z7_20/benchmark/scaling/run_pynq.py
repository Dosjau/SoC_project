#!/usr/bin/env python3
"""Load the verified D8 overlay and run the paired ARM/FPGA Linux benchmark."""

import argparse
import hashlib
import json
import os
import platform
import subprocess
import sys
from pathlib import Path


def cpu_frequencies():
    return {
        str(path.parent.parent.name): path.read_text().strip()
        for path in Path("/sys/devices/system/cpu").glob("cpu[0-9]*/cpufreq/scaling_cur_freq")
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bit", type=Path, default=Path("fcs_overlay_d8.bit"))
    parser.add_argument("--output", type=Path, default=Path("pynq_capture"))
    args = parser.parse_args()
    if os.geteuid() != 0:
        parser.error("run with the board's privileged PYNQ Python environment")
    from pynq import Clocks, Overlay

    bit = args.bit.resolve(strict=True)
    if not bit.with_suffix(".hwh").is_file():
        parser.error("the overlay requires the matching .hwh")
    runner = bit.parent / "scale_arm"
    if not runner.is_file():
        parser.error("scale_arm must be next to the exact bitstream")
    args.output.mkdir()

    overlay = Overlay(str(bit), download=False)
    ip = overlay.ip_dict.get("fcs_mpc_0", {})
    if (ip.get("type"), ip.get("phys_addr")) != ("xilinx.com:axi_lite_d8:fcs_mpc:1.0", 0x40000000):
        raise RuntimeError(f"unexpected D8 instance or register address: {ip}")
    overlay.download()
    pl_mhz = Clocks.fclk0_mhz
    if abs(pl_mhz - 100.0) > 0.1:
        raise RuntimeError(f"expected a 100 MHz PL clock, received {pl_mhz} MHz")

    meta = {"uname": list(platform.uname()), "timer": "CLOCK_MONOTONIC_RAW", "pl_mhz": pl_mhz,
            "ip_type": ip["type"], "ip_address": hex(ip["phys_addr"]),
            "bit_sha256": hashlib.sha256(bit.read_bytes()).hexdigest(),
            "runner_sha256": hashlib.sha256(runner.read_bytes()).hexdigest(),
            "cpu_affinity": sorted(os.sched_getaffinity(0)), "cpu_khz_before": cpu_frequencies()}
    completed = subprocess.run([str(runner), str((args.output / "results.bin").resolve())],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    meta["cpu_khz_after"] = cpu_frequencies()
    meta["benchmark_exit"] = completed.returncode
    (args.output / "metadata.json").write_text(json.dumps(meta, indent=2) + "\n")
    (args.output / "run.log").write_text(completed.stdout)
    if not (args.output / "results.bin").is_file():
        raise RuntimeError(completed.stdout or f"Benchmark exited with status {completed.returncode}")
    subprocess.run([sys.executable, str(Path(__file__).with_name("scale.py")), "decode",
                    str(args.output / "results.bin"), str(args.output / "samples.csv"),
                    str(args.output / "summary.csv"), "--platform", "pynq-linux"], check=True)
    if completed.returncode:
        raise RuntimeError(completed.stdout)


if __name__ == "__main__":
    main()
