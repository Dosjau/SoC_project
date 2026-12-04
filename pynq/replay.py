#!/usr/bin/env python3
"""Replay the team AXI-Lite trace on a PYNQ-Z1 overlay and time each batch."""

import argparse
import csv
import itertools
import math
import statistics
import struct
import time
from pathlib import Path


AP_CTRL = 0x000
PREV_INIT = 0x010
IDX_OUT = 0x018
WEIGHTS = 0x020
COST_OUT = 0x040
N_JOINTS = 0x050
RESET = 0x058
INPUTS = 0x080
PARAMETERS = 0x100
AP_START = 1 << 0
AP_DONE = 1 << 1
AP_IDLE = 1 << 2
PERIOD_NS = 31_250
IP_TYPE = "xilinx.com:axi_lite:fcs_mpc:1.0"
INPUT_COLUMNS = ("id", "iq", "we", "we_ref", "ct", "st")


def f32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def float_bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


def nominal_coefficients():
    # Match the single-precision operation order used by Simulink and C-sim.
    ts = f32(1 / 32000)
    ts_l = f32(ts / f32(0.00045))
    a_r = f32(1 - f32(ts_l * 0.5))
    kt = f32(10.5 * f32(0.008667))
    b_iq = f32(f32(f32(ts * 7) * kt) / f32(0.0000044))
    vscale = f32(ts_l * 48)
    speed_scale = f32(0.8)
    kw12 = f32(1 / f32(speed_scale * speed_scale))
    return (a_r, a_r, 1, b_iq, 0, vscale, vscale, 400), (kw12, f32(3 * kw12), 5, 0, 0)


class AxiLiteMpc:
    def __init__(self, mmio, joints, timeout_s):
        if not 1 <= joints <= 4 or not math.isfinite(timeout_s) or timeout_s <= 0:
            raise ValueError("joints must be 1–4 and timeout must be positive and finite")
        self.mmio = mmio
        self.joints = joints
        self.timeout_ns = int(timeout_s * 1_000_000_000)

    def configure(self):
        if not self.mmio.read(AP_CTRL) & AP_IDLE:
            raise RuntimeError("FCS-MPC is busy at configuration")
        params, weights = nominal_coefficients()
        self.mmio.write(AP_CTRL, 0)
        self.mmio.write(WEIGHTS, struct.pack("<5f", *weights))
        self.mmio.write(PARAMETERS, struct.pack("<8f", *params) * self.joints)
        self.mmio.write(N_JOINTS, self.joints)
        self.mmio.write(PREV_INIT, 0x01010101)

    def step(self, sample, reset):
        if len(sample) != 4 * len(INPUT_COLUMNS) * self.joints:
            raise ValueError("sample must contain six float words per active joint")
        begin = time.perf_counter_ns()
        # A control read clears any previous done indication.
        if not self.mmio.read(AP_CTRL) & AP_IDLE:
            raise RuntimeError("FCS-MPC is busy before start")
        self.mmio.write(INPUTS, sample)
        self.mmio.write(RESET, int(reset))
        start = time.perf_counter_ns()
        self.mmio.write(AP_CTRL, AP_START)
        deadline = start + self.timeout_ns
        while not self.mmio.read(AP_CTRL) & AP_DONE:
            if time.perf_counter_ns() >= deadline:
                raise TimeoutError("Timed out waiting for FCS-MPC ap_done")
        done = time.perf_counter_ns()
        index_word = self.mmio.read(IDX_OUT)
        indices = tuple((index_word >> (8 * joint)) & 0xFF for joint in range(self.joints))
        costs = tuple(self.mmio.read(COST_OUT + 4 * joint) for joint in range(self.joints))
        end = time.perf_counter_ns()
        return indices, costs, (start - begin, done - start, end - done, end - begin)

    def check_slot_order(self):
        self.configure()
        params, _ = nominal_coefficients()
        no_voltage = (*params[:5], 0, 0, params[7])
        seeds = (2, 5, 7, 8)
        self.mmio.write(PARAMETERS, struct.pack("<8f", *no_voltage) * self.joints)
        self.mmio.write(PREV_INIT, int.from_bytes(bytes(seeds), "little"))
        sample = struct.pack("<6f", 0, 0, 0, 0, 1, 0) * self.joints
        indices, costs, _ = self.step(sample, reset=True)
        if indices != seeds[:self.joints] or any(costs):
            raise RuntimeError(f"slot-order smoke test returned indices {indices}, costs {costs}")


def read_trace(path, limit, joints):
    with path.open(newline="", encoding="utf-8-sig") as file:
        rows = csv.DictReader(file)
        required = {"k", "prev_idx", "idx", "cost", *INPUT_COLUMNS}
        if not required.issubset(rows.fieldnames or ()):
            raise ValueError("expected the compact Maxon trace with prev_idx and cost")
        previous = 1
        last_step = None
        samples = []
        for row in itertools.islice(rows, limit or None):
            step, prior, expected = (int(row[key]) for key in ("k", "prev_idx", "idx"))
            cost = float(row["cost"])
            values = tuple(float(row[key]) for key in INPUT_COLUMNS)
            if (prior != previous or not 1 <= expected <= 8 or not math.isfinite(cost)
                    or cost < 0 or not all(map(math.isfinite, values))
                    or (last_step is not None and step != last_step + 1)):
                raise ValueError(f"invalid or discontinuous golden sample at k={step}")
            samples.append((step, struct.pack("<6f", *values) * joints, expected, float_bits(cost)))
            previous, last_step = expected, step
    if not samples:
        raise ValueError("the golden trace contains no samples")
    return samples


def run_replay(mpc, samples):
    mpc.configure()
    records = []
    for frame, (step, sample, expected, cost) in enumerate(samples):
        indices, costs, timing = mpc.step(sample, reset=frame == 0)
        for joint, (actual_index, actual_cost) in enumerate(zip(indices, costs)):
            if actual_index != expected or actual_cost != cost:
                raise RuntimeError(
                    f"k={step}, slot {joint}: index {actual_index} vs {expected}, "
                    f"cost bits 0x{actual_cost:08x} vs 0x{cost:08x}"
                )
        records.append((step, *timing))
    return records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bit", type=Path, required=True)
    parser.add_argument("--trace", type=Path, required=True)
    parser.add_argument("--joints", type=int, choices=range(1, 5), default=4)
    parser.add_argument("--samples", type=int, default=128, help="first N rows, or 0 for all")
    parser.add_argument("--timeout-s", type=float, default=0.1)
    parser.add_argument("--output", type=Path, help="save timing per batch as CSV")
    args = parser.parse_args()
    if args.samples < 0:
        parser.error("--samples must be nonnegative")
    if not math.isfinite(args.timeout_s) or args.timeout_s <= 0:
        parser.error("--timeout-s must be positive and finite")
    if not args.bit.is_file() or not args.bit.with_suffix(".hwh").is_file():
        parser.error("--bit must have a matching .hwh file")
    if args.output and args.output.exists():
        parser.error("--output already exists")
    samples = read_trace(args.trace, args.samples, args.joints)

    from pynq import MMIO, Overlay
    from pynq.ps import Clocks

    overlay = Overlay(str(args.bit), download=False)
    ip = overlay.ip_dict.get("fcs_mpc_0")
    if not ip or ip.get("type") != IP_TYPE or ip["addr_range"] < 0x180:
        raise RuntimeError(f"overlay does not describe the expected {IP_TYPE} instance")
    overlay.download()
    print(f"PL clock FCLK0: {Clocks.fclk0_mhz:.3f} MHz")
    mpc = AxiLiteMpc(MMIO(ip["phys_addr"], ip["addr_range"]), args.joints, args.timeout_s)
    mpc.check_slot_order()
    print("PASS slot-order and reset smoke test")
    records = run_replay(mpc, samples)

    labels = ("k", "writes_ns", "start_to_done_observed_ns", "reads_ns", "total_ns")
    if args.output:
        with args.output.open("x", newline="", encoding="utf-8") as file:
            writer = csv.writer(file)
            writer.writerow(labels)
            writer.writerows(records)
    print(f"PASS {len(records)} batches × {args.joints} joints, exact indices and costs")
    for column, label in enumerate(labels[1:], 1):
        values = sorted(record[column] for record in records)
        p95 = values[math.ceil(0.95 * len(values)) - 1]
        print(f"{label}: median {statistics.median(values):.0f}, p95 {p95}, max {values[-1]}")
    missed = sum(row[-1] > PERIOD_NS for row in records)
    print(f"Host deadlines exceeded: {missed}/{len(records)} (budget {PERIOD_NS} ns)")


if __name__ == "__main__":
    main()
