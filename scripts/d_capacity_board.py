#!/usr/bin/env python3
"""Prepare and audit a full-slot AXI-Lite controller run on Arty."""

import argparse
import re
import struct
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from random import Random

PROJECT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT / "pynq"))
from replay import float_bits, nominal_coefficients, read_trace


def register_map(header, handoff, joints):
    values = {key: int(value, 0) for key, value in re.findall(
        r"^#define\s+XFCS_MPC_CTRL_(\w+)\s+(0x[0-9a-fA-F]+|\d+)\s*$",
        header.read_text(encoding="ascii"), flags=re.M,
    )}
    expected_depths = {"X": 6 * joints, "PAR": 8 * joints, "W": 5,
                       "PREV_INIT": joints, "IDX_OUT": joints, "COST_OUT": joints}
    for key, depth in expected_depths.items():
        if values.get(f"DEPTH_{key}") != depth:
            raise ValueError(f"{key} register depth does not match {depth}")
        expected_width = 8 if key in {"PREV_INIT", "IDX_OUT"} else 32
        if values.get(f"WIDTH_{key}") != expected_width:
            raise ValueError(f"{key} register width does not match {expected_width}")

    tree = ET.parse(handoff)
    instance = tree.find(".//MODULE[@INSTANCE='fcs_mpc_0']")
    if instance is None or instance.get("VLNV") != "xilinx.com:axi_lite_dcap:fcs_mpc:1.0":
        raise ValueError("the HWH must describe the extended-capacity D overlay")
    ranges = {(int(node.attrib["BASEVALUE"], 0), int(node.attrib["HIGHVALUE"], 0))
              for node in tree.findall(".//MEMRANGE[@INSTANCE='fcs_mpc_0']")}
    if len(ranges) != 1:
        raise ValueError(f"expected a unique AXI-Lite mapping: {ranges}")
    base, high = ranges.pop()
    if base != 0x40000000:
        raise ValueError(f"unexpected IP base address: 0x{base:08x}")
    offsets = {key.lower(): values[f"ADDR_{key}_BASE"] for key in expected_depths}
    offsets.update(ctrl=values["ADDR_AP_CTRL"], count=values["ADDR_N_JOINTS_DATA"],
                   reset=values["ADDR_RESET_DATA"])
    spans = []
    for key, offset in offsets.items():
        width = 1 if key in {"prev_init", "idx_out"} else 4
        length = ((expected_depths.get(key.upper(), 1) * width + 3) // 4) * 4
        if offset % 4 or base + offset + length - 1 > high:
            raise ValueError(f"register {key} extends outside the mapped IP")
        spans.append((offset, offset + length, key))
    spans.sort()
    for (_, previous_end, previous), (current_start, _, current) in zip(spans, spans[1:]):
        if previous_end > current_start:
            raise ValueError(f"register ranges overlap: {previous} and {current}")
    return {"base": base, "size": high - base + 1,
            **{name: base + offset for name, offset in offsets.items()}}


def pack_words(values):
    return b"".join(struct.pack("<I", value) for value in values)


def pad_indices(indices):
    packed = bytes(indices)
    return packed + bytes((-len(packed)) % 4)


def prepare(header, handoff, joints, trace, output):
    regs = register_map(header, handoff, joints)
    samples = list(read_trace(trace, 0, 1))
    starts = list(range(len(samples) - 1))
    Random(402).shuffle(starts)
    slots = [starts[j % len(starts)] for j in range(joints)]
    params, weights = nominal_coefficients()
    output.mkdir()
    config = ["# Register map generated from the HLS header and Vivado HWH.",
              f"set joints {joints}"]
    config.extend(f"set {name}_addr 0x{value:x}" for name, value in regs.items())
    (output / "register_map.tcl").write_text("\n".join(config) + "\n", encoding="ascii")
    (output / "params.bin").write_bytes(pack_words(map(float_bits, params)) * joints)
    (output / "weights.bin").write_bytes(pack_words(map(float_bits, weights)))
    (output / "weights_zero.bin").write_bytes(bytes(20))
    (output / "seeds.bin").write_bytes(pad_indices(
        1 if start == 0 else samples[start - 1][2] for start in slots
    ))

    for step in (0, 1):
        frame = [samples[start + step] for start in slots]
        (output / f"inputs_{step}.bin").write_bytes(b"".join(row[1] for row in frame))
        (output / f"expected_index_{step}.bin").write_bytes(bytes(row[2] for row in frame))
        (output / f"expected_cost_{step}.bin").write_bytes(pack_words(row[3] for row in frame))
    neutral = pack_words((0, 0, 0, 0, 0x3f800000, 0))
    (output / "inputs_tie.bin").write_bytes(neutral * joints)
    (output / "expected_index_tie.bin").write_bytes((output / "expected_index_1.bin").read_bytes())
    (output / "expected_cost_tie.bin").write_bytes(bytes(4 * joints))
    print(f"Prepared {joints} slots with {len(set(slots))} distinct Maxon start rows. "
          f"AXI window {regs['size']:#x}.")


def audit(directory):
    joints = len((directory / "expected_index_0.bin").read_bytes())
    for phase in ("0", "1", "tie"):
        idx = (directory / f"actual_index_{phase}.bin").read_bytes()
        cost = (directory / f"actual_cost_{phase}.bin").read_bytes()
        if len(idx) != (joints + 3) // 4 * 4 or len(cost) != joints * 4:
            raise ValueError(f"{phase}: incomplete register readback")
        expected_idx = (directory / f"expected_index_{phase}.bin").read_bytes()
        expected_cost = (directory / f"expected_cost_{phase}.bin").read_bytes()
        for joint in range(joints):
            start = 4 * joint
            if idx[joint] != expected_idx[joint] or cost[start:start + 4] != expected_cost[start:start + 4]:
                raise ValueError(f"{phase}: output differs at slot {joint}")
        print(f"PASS phase={phase} slots={joints} exact_index_and_cost={joints}")
    print(f"SOC_D_CAPACITY_BOARD_PASS {joints}")


def main():
    cmd = argparse.ArgumentParser(description=__doc__)
    sub = cmd.add_subparsers(dest="action", required=True)
    prep = sub.add_parser("prepare")
    prep.add_argument("header", type=Path)
    prep.add_argument("handoff", type=Path)
    prep.add_argument("joints", type=int)
    prep.add_argument("output", type=Path)
    prep.add_argument("--trace", type=Path, default=PROJECT / "traces" / "maxon_repeat.csv")
    check = sub.add_parser("audit")
    check.add_argument("directory", type=Path)
    args = cmd.parse_args()
    if args.action == "prepare":
        prepare(args.header, args.handoff, args.joints, args.trace, args.output)
    else:
        audit(args.directory)


if __name__ == "__main__":
    main()
