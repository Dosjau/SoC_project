#!/usr/bin/env python3
"""Emit the same single-precision AXI-Lite transactions as the PYNQ driver."""

import importlib.util
import struct
from pathlib import Path


WORK = Path(__file__).resolve().parent
REPO = WORK.parents[2]
spec = importlib.util.spec_from_file_location("pynq_replay", REPO / "pynq" / "replay.py")
replay = importlib.util.module_from_spec(spec)
spec.loader.exec_module(replay)


def words(values):
    return "{ " + ", ".join(f"0x{value:08x}u" for value in values) + " }"


params, weights = replay.nominal_coefficients()
rows = replay.read_trace(REPO / "traces" / "maxon_repeat.csv", 128, 1)
if [row[0] for row in rows] != list(range(128)):
    raise SystemExit("Expected the first 128 Maxon samples, k=0..127")

with (WORK / "vectors.inc").open("w", encoding="ascii", newline="\n") as out:
    out.write("static const uint32_t parameters[8] = ")
    out.write(words(map(replay.float_bits, params)) + ";\n")
    out.write("static const uint32_t weights[5] = ")
    out.write(words(map(replay.float_bits, weights)) + ";\n")
    out.write("static const struct Vector vectors[] = {\n")
    for k, packed, index, cost in rows:
        expected_indices = int.from_bytes(bytes([index]) * 4, "little")
        out.write(f"    {{ {words(struct.unpack('<6I', packed))}, ")
        out.write(f"0x{expected_indices:08x}u, 0x{cost:08x}u }}, /* k={k} */\n")
    out.write("};\n")
