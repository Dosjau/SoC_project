"""Program the matched overlay and capture one AXI-Lite transaction per frame."""
import hashlib
import json
import os
import platform
import subprocess
from pathlib import Path

from pynq import Clocks, Overlay

bit = Path("fcs_arty_dcap5461.bit").resolve()
digest = hashlib.sha256(bit.read_bytes()).hexdigest()
if digest != "6833160af3fd7dc9f99f26cf55140600299e1f1ee33fa376681ef809074c76f6":
    raise ValueError("Unexpected bitstream")
overlay = Overlay(str(bit), download=False)
ips = [ip for ip in overlay.ip_dict.values()
       if ip.get("type") == "xilinx.com:axi_lite_dcap:fcs_mpc:1.0"]
if len(ips) != 1 or (ips[0]["phys_addr"], ips[0]["addr_range"]) != (0x40000000, 0x80000):
    raise ValueError("Unexpected accelerator mapping")
overlay.download()
if abs(Clocks.fclk0_mhz - 100) > 0.1:
    raise ValueError("Unexpected PL clock")
os.sched_setaffinity(0, {0})
meta = dict(board="Arty Z7-20", linux=platform.uname()._asdict(),
            timer="CLOCK_MONOTONIC_RAW", pl_mhz=Clocks.fclk0_mhz,
            bit_sha256=digest, cpu_affinity=sorted(os.sched_getaffinity(0)),
            ip_type=ips[0]["type"], base=hex(ips[0]["phys_addr"]))
p = subprocess.run(["./capture_linux"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
meta["exit"] = p.returncode
Path("metadata.json").write_text(json.dumps(meta, indent=2))
Path("board.log").write_bytes(p.stdout)
print(p.stdout.decode(), flush=True)
raise SystemExit(p.returncode)
