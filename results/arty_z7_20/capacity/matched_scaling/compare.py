"""Verify the binary capture and pair it with the original ARM measurements."""
import argparse
import csv
import io
import math
import statistics
import struct
import zipfile
from pathlib import Path

SIZES = (1, 2, 4, 8, 9, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 5460, 5461)


def summary(values):
    a = sorted(values)
    return min(a), statistics.median(a), a[math.ceil(0.95 * len(a))-1], max(a)


def compare(binary, arm_archive, output):
    data = binary.read_bytes()
    if len(data) != 2592:
        raise ValueError(f"Unexpected capture size: {len(data)}")
    magic, status, checked, measured, *_ = struct.unpack_from("<8I", data)
    tick_rate = {0x46504341: 325, 0x4650434c: 1000}.get(magic)
    if tick_rate is None or (status, checked, measured) != (0, 22*sum(SIZES), 320):
        raise ValueError(f"Incomplete or invalid capture: {magic:#x}, {status}, {checked}, {measured}")
    with zipfile.ZipFile(arm_archive) as z:
        raw_arm = list(csv.DictReader(io.StringIO(z.read("arm_results/raw.csv").decode())))
        arm_summary = {int(r["joints"]): r for r in csv.DictReader(io.StringIO(z.read("arm_results/summary.csv").decode()))}
        log = z.read("arm_results/run.log").decode()
        if any(f"PASS n={n} calls=20 " not in log for n in SIZES):
            raise ValueError("Incomplete Linux validation log")
    arm = {(int(r["joints"]),int(r["repeat"]),int(r["frame"])):int(r["elapsed_ns"]) for r in raw_arm}
    if len(raw_arm) != 320 or len(arm) != 320:
        raise ValueError("Unexpected Linux sample keys")
    output.mkdir(exist_ok=True, parents=True)
    with (output/"paired_samples.csv").open("w", newline="") as raw, (output/"comparison.csv").open("w", newline="") as totals:
        rows, totals = csv.writer(raw), csv.writer(totals)
        rows.writerow(["joints","repeat","frame","reset","fpga_full_ticks","fpga_start_done_ticks","fpga_ticks_per_us","fpga_full_us","fpga_start_done_us","linux_arm_ns","linux_arm_us"])
        totals.writerow(["joints","calls","fpga_min_us","fpga_median_us","fpga_p95_us","fpga_max_us","arm_min_us","arm_median_us","arm_p95_us","arm_max_us","arm_over_fpga_median","fpga_deadline_misses","arm_deadline_misses"])
        off = 32
        for n in SIZES:
            fpga, cpu = [], []
            for repeat in range(1,11):
                for frame in (0,1):
                    full, core = struct.unpack_from("<II",data,off)
                    off += 8
                    if not 0 < core < full < 325000000:
                        raise ValueError(f"Invalid timestamps for {n}/{repeat}/{frame}")
                    ns = arm[n,repeat,frame]
                    rows.writerow([n,repeat,frame,1-frame,full,core,tick_rate,f"{full/tick_rate:.6f}",f"{core/tick_rate:.6f}",ns,f"{ns/1000:.3f}"])
                    fpga.append(full/tick_rate)
                    cpu.append(ns/1000)
            fa, ca = summary(fpga), summary(cpu)
            for key, value in zip(("min_us","median_us","p95_us","max_us"), ca):
                if abs(float(arm_summary[n][key])-value)>1e-5:
                    raise ValueError(f"ARM raw/summary disagree for {n} and {key}")
            totals.writerow([n,20,*[f"{v:.6f}" for v in (*fa,*ca)],f"{ca[1]/fa[1]:.5f}",sum(v>31.25 for v in fpga),sum(v>31.25 for v in cpu)])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("binary","arm_archive","output"):
        parser.add_argument(name,type=Path)
    args = parser.parse_args()
    compare(args.binary,args.arm_archive,args.output)
