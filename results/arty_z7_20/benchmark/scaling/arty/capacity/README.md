# D8 capacity on Arty Z7-20

The AXI-Lite D8 IP supports eight joints per invocation. Its C++ top
returns immediately for counts outside 1–8.

On the board, a valid call for eight joints matched all eight golden
indices and costs. Calls with counts of 9, 16 and 32 each asserted
`AP_DONE` and left all ten output words at their previous values. The
test supplied new inputs to the eight implemented slots before each
out-of-range call. A subsequent valid call processed those inputs and
returned fresh golden outputs.

The same IP also processed 33 logical joints in five consecutive calls
of 8, 8, 8, 8 and 1 slot. Reloading each batch's previous indices
preserved joint history. All 132 index and cost pairs matched the Maxon
reference over four frames. JTAG was used for this functional test.

From the repository root, regenerate the fixture with
`python -B results/arty_z7_20/benchmark/scaling/arty/capacity/generate_capacity_vectors.py . capacity_vectors.txt`.
Run `xsdb.bat verify_capacity.tcl fcs_arty_d8.bit <board-serial> capacity_vectors.txt`
from a short ASCII staging directory with the D8 bitstream and an
initialized Arty at 100 MHz.

[XSDB capture](capacity.log) · [Test script](verify_capacity.tcl) · [Input vectors](capacity_vectors.txt)
