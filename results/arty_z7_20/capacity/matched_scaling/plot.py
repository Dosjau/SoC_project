"""Plot a validated comparison.csv on logarithmic axes."""
import csv
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter

def plot(source):
    with source.open() as f:
        rows = list(csv.DictReader(f))
    joints = [int(r["joints"]) for r in rows]
    fig, axis = plt.subplots(figsize=(9, 5), layout="constrained")
    for tag, label, color, marker in [
        ("arm", "Cortex-A9 · software call", "#9d3f16", "s"),
        ("fpga", "Arty Z7-20 · full AXI-Lite step", "#016d76", "o"),
    ]:
        median = [float(r[tag+"_median_us"]) for r in rows]
        axis.fill_between(joints, [float(r[tag+"_min_us"]) for r in rows],
                          [float(r[tag+"_max_us"]) for r in rows], color=color, alpha=0.15)
        axis.plot(joints, median, label=label, color=color, marker=marker, markersize=4)
    axis.axhline(31.25, color="#474747", ls="--", label="31.25 µs deadline")
    axis.set(xscale="log", yscale="log", xlabel="Active joints per call", ylabel="Elapsed time (µs)",
             title="Median control-step latency across 20 calls per size")
    axis.set_xticks([1,4,8,32,128,512,2048,5461])
    axis.xaxis.set_major_formatter(FuncFormatter(lambda x, _: f"{x:,.0f}"))
    axis.grid(alpha=0.2)
    axis.legend()
    fig.savefig(source.with_name("latency.png"), dpi=180)

if __name__ == "__main__":
    plot(Path(sys.argv[1]))
