# Four independent joint histories on Arty Z7-20

B, C and D ran on the physical Arty Z7-20 with the PL clock configured for
100 MHz. Each of the 128 frames supplied different inputs to all four slots.
The Maxon windows began at rows 0, 1000, 2500 and 6000. The initial switching
indices were 1, 3, 7 and 6 respectively. A reset step verified all four seeds.

Each Maxon step checked the switching index and the exact binary32 cost from
the corresponding Maxon window. After every step, a separate call with zero
weights and reset disabled checked that each slot retained its own last
switching index and returned zero cost.

| Architecture | Golden output matches | Retained-index matches | Frames with four different indices | Data and log |
|---|---:|---:|---:|---|
| B | 512 / 512 | 512 / 512 | 44 / 128 | [CSV](B.csv), [log](B.log) |
| C | 512 / 512 | 512 / 512 | 44 / 128 | [CSV](C.csv), [log](C.log) |
| D | 512 / 512 | 512 / 512 | 44 / 128 | [CSV](D.csv), [log](D.log) |

All four costs were distinct in every Maxon frame. The decoded CSVs match
byte-for-byte across the three architectures.

[Input vectors](mixed_vectors.txt) and
[reproduction instructions](../REPRODUCE.md#validate-four-independent-joint-histories).

[Test script](../verify_mixed.tcl) and [vector generator and log audit](../mixed_joint_vectors.py).
