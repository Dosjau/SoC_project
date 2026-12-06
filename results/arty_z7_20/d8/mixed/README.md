# Eight independent input windows on Arty D8

The published D8 IP ran on the physical Arty Z7-20 at 100 MHz PL with the ARM global timer at 325 MHz. Each joint received its own 64-row Maxon window. The window starts were 0, 1000, 2500, 4500, 6000, 6500, 7500 and 8000. Five measured replays followed one warm-up.

The reset test passed with all eight distinct seeds 1 through 8. After each normal frame, a separate zero-weight diagnostic call without reset checked that all eight slots retained their own last switching index and returned zero cost.

Full-step timing includes the idle check, all 48 input writes, reset and start writes, the DONE poll and reads of both index words and all eight costs. The diagnostic call runs outside that interval.

All 2,560 golden outputs and 2,560 retained-index checks passed.

| Metric | Samples | Median (us) | P95 (us) | Max (us) | Over 31.25 us |
|---|---:|---:|---:|---:|---:|
| START to DONE | 320 | 19.237 | 19.237 | 19.240 | 0 |
| Full step | 320 | 30.609 | 30.622 | 30.680 | 0 |

The observed worst full step was 30.680 us, leaving 0.570 us against the 31.25 us period.

[Raw CSV](D8_mixed.csv), [board capture log](D8_mixed_capture.log) and [reproduction procedure](../../benchmark/REPRODUCE.md#d8-with-eight-independent-inputs).

[ARM benchmark source](../../benchmark/benchmark.c) and [vector generation and audit](../../benchmark/mixed_joint_vectors.py).
