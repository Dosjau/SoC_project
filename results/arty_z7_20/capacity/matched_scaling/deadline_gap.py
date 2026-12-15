"""Decode the separate three-size FPGA measurement between 4 and 8 joints."""
import csv
import struct
import sys
from pathlib import Path
from compare import summary

def decode(path):
    sizes = (5, 6, 7)
    data = path.read_bytes()
    if len(data) != 512 or struct.unpack_from("<4I", data) != (0x4650434c, 0, 396, 60):
        raise ValueError("Incomplete Linux deadline-gap capture")
    samples = iter(struct.iter_unpack("<II", data[32:]))
    with path.with_name("samples.csv").open("w", newline="") as raw, path.with_name("summary.csv").open("w", newline="") as totals:
        detail, stats = csv.writer(raw), csv.writer(totals)
        detail.writerow(("joints","repeat","frame","full_ns","start_done_ns"))
        stats.writerow(("joints","calls","min_us","median_us","p95_us","max_us","deadline_misses"))
        for n in sizes:
            times = []
            for repeat in range(1,11):
                for frame in (0,1):
                    full, core = next(samples)
                    if not 0 < core < full:
                        raise ValueError("Invalid sample")
                    times.append(full/1000)
                    detail.writerow((n,repeat,frame,full,core))
            stats.writerow((n,len(times),*summary(times),sum(t>31.25 for t in times)))

if __name__ == "__main__":
    decode(Path(sys.argv[1]))
