"""Stage the single-call FPGA comparison next to Even's verified fixtures."""
from pathlib import Path
import argparse
import hashlib
import shutil

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]


def prepare(work, bit_dir):
    work.mkdir(parents=True, exist_ok=False)
    kit = HERE.parent / "arm"
    for line in (kit / "SHA256SUMS").read_text().splitlines():
        digest, name = line.split()
        if hashlib.sha256((kit / name).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Hash mismatch: {name}")
    fixtures = kit / "fixtures"
    blob = bytearray()
    for kind, size in (("inputs", 5461*24), ("expected_cost", 5461*4), ("expected_index", 5461)):
        for frame in range(2):
            part = (fixtures / f"{kind}_{frame}.bin").read_bytes()
            if len(part) != size:
                raise ValueError("Unexpected frame size")
            blob.extend(part)
            blob.extend(bytes((-len(blob)) % 4))
    blob.extend(bytes(21*16384-len(blob)))
    (work / "fixture.bin").write_bytes(blob)
    bit = bit_dir / "fcs_arty_dcap5461.bit"
    if hashlib.sha256(bit.read_bytes()).hexdigest() != "6833160af3fd7dc9f99f26cf55140600299e1f1ee33fa376681ef809074c76f6":
        raise ValueError("Unexpected capacity bitstream")
    for src in [bit, bit.with_suffix(".hwh"), bit_dir / "xfcs_mpc_hw.h",
                HERE / "capture.c", HERE / "run_linux.py", HERE / "capture.tcl",
                *(fixtures / f"{k}.bin" for k in ("params","weights","seeds")),
                *(ROOT / "results/arty_z7_20/benchmark" / k for k in ("start.S","ocm.ld"))]:
        shutil.copyfile(src, work / src.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--bit-dir", type=Path, default=ROOT / "build/arty_z7_20/dcap5461")
    args = parser.parse_args()
    prepare(args.work, args.bit_dir)
