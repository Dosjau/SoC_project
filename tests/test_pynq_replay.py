import re
import runpy
import struct
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
R = runpy.run_path(str(ROOT / "pynq" / "replay.py"))


class FakeMmio:
    def __init__(self, replies, stall=False):
        self.replies = iter(replies)
        self.stall = stall
        self.pending = False
        self.done = True  # Simulate a stale indication cleared at configuration.
        self.registers = {}
        self.starts = []
        self.completed = 0

    def write(self, offset, value):
        self.registers[offset] = value
        if offset == R["AP_CTRL"] and value == R["AP_START"]:
            self.starts.append((self.registers[R["RESET"]], self.registers[R["INPUTS"]]))
            self.pending = True
            self.wait_reads = 2
            self.done = False

    def read(self, offset):
        if offset == R["AP_CTRL"]:
            if self.pending and not self.stall:
                self.wait_reads -= 1
                if self.wait_reads == 0:
                    index_word, cost = next(self.replies)
                    self.registers[R["IDX_OUT"]] = index_word
                    for joint in range(4):
                        self.registers[R["COST_OUT"] + 4 * joint] = cost
                    self.pending = False
                    self.done = True
                    self.completed += 1
            status = (0 if self.pending else R["AP_IDLE"]) | (R["AP_DONE"] if self.done else 0)
            self.done = False
            return status
        if self.pending:
            raise AssertionError("an output was read before ap_done")
        return self.registers[offset]


class ReplayTest(unittest.TestCase):
    def test_offsets_match_generated_driver(self):
        header = (ROOT / "results/hls/axi_lite_dual/xfcs_mpc_hw.h").read_text()
        offsets = dict(re.findall(r"#define XFCS_MPC_CTRL_ADDR_(\w+)\s+(0x[0-9a-f]+)", header))
        names = {
            "AP_CTRL": "AP_CTRL", "PREV_INIT": "PREV_INIT_BASE", "IDX_OUT": "IDX_OUT_BASE",
            "WEIGHTS": "W_BASE", "COST_OUT": "COST_OUT_BASE", "N_JOINTS": "N_JOINTS_DATA",
            "RESET": "RESET_DATA", "INPUTS": "X_BASE", "PARAMETERS": "PAR_BASE",
        }
        for driver, hardware in names.items():
            self.assertEqual(R[driver], int(offsets[hardware], 16))

    def test_batch_and_register_layout(self):
        samples = R["read_trace"](ROOT / "traces" / "maxon_repeat.csv", 8, 3)
        io = FakeMmio((index * 0x01010101, cost) for _, _, index, cost in samples)
        results = R["run_replay"](R["AxiLiteMpc"](io, 3, 0.1), samples)

        self.assertEqual(len(results), 8)
        self.assertEqual(io.completed, 8)
        self.assertEqual(io.registers[R["N_JOINTS"]], 3)
        self.assertEqual(io.registers[R["PREV_INIT"]], 0x01010101)
        self.assertEqual(len(io.registers[R["PARAMETERS"]]), 96)
        self.assertEqual([reset for reset, _ in io.starts], [1] + [0] * 7)
        self.assertEqual([packet for _, packet in io.starts], [row[1] for row in samples])
        self.assertEqual(struct.unpack_from("<f", io.starts[0][1], 20)[0], -1.0)
        for _, write_ns, wait_ns, read_ns, total_ns in results:
            self.assertEqual(total_ns, write_ns + wait_ns + read_ns)

    def test_independent_slot_order(self):
        io = FakeMmio([(0x08070502, 0)])
        R["AxiLiteMpc"](io, 4, 0.1).check_slot_order()
        self.assertEqual(io.registers[R["PREV_INIT"]], 0x08070502)
        self.assertEqual(struct.unpack_from("<2f", io.registers[R["PARAMETERS"]], 20), (0, 0))

    def test_timeout_and_cost_mismatch(self):
        sample = struct.pack("<6f", 0, 0, 0, 0, 1, 0)
        stalled = R["AxiLiteMpc"](FakeMmio((), stall=True), 1, 0.0001)
        stalled.configure()
        with self.assertRaises(ValueError):
            stalled.step(b"", reset=True)
        with self.assertRaises(TimeoutError):
            stalled.step(sample, reset=True)
        wrong = R["AxiLiteMpc"](FakeMmio([(1, 1)]), 1, 0.1)
        with self.assertRaisesRegex(RuntimeError, r"k=0, slot 0.*cost bits"):
            R["run_replay"](wrong, [(0, sample, 1, 0)])


if __name__ == "__main__":
    unittest.main()
