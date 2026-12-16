# Predictive controller implementations

The three-step solver evaluates eight inverter states per level. Each joint has its own previous switching index. Predictions that share a prefix reuse its intermediate results. At the final level, 512 candidates compete against the current best score. Strict comparison preserves an incumbent on equal cost.

| Files | Entry points and intended use |
|---|---|
| [fcs_mpc.h](fcs_mpc.h), [fcs_mpc.cpp](fcs_mpc.cpp) | Direct-port prototype. Single-joint test and early `fcs_mpc_multi4` and `fcs_mpc_multi4_hybrid` schedules. |
| [axi_lite/fcs_mpc.h](axi_lite/fcs_mpc.h), [axi_lite/fcs_mpc.cpp](axi_lite/fcs_mpc.cpp) | Team-derived AXI-Lite top `fcs_mpc`, used for the CPU benchmark and FPGA builds. The header defines enum order and array sizes. |
| [LEVEL3 patch](../report/final/optimization/02_level3/level3.patch) | Separate experiment sharing parent products across pairs of candidate endings. [Build instructions](../docs/BUILD.md) keep experiments separate from the default kernel. |

## AXI-Lite build switches

| Build | Compiler definition | Slots and scheduling |
|---|---|---|
| B | `FCS_MPC_AXI_LITE_REPLICATED` | Four search units in parallel |
| C | `FCS_MPC_AXI_LITE_SHARED` | One unit reused for four joints |
| D | Default four-slot build | Two units reused across two groups |
| D8 | `FCS_MPC_AXI_LITE_D8` | Four units reused across two groups |
| Extended | D8 plus `FCS_MPC_AXI_LITE_D_CAPACITY=N` | N slots, groups of up to four |

Use the same slot-count definitions on both sides of any C++ call. The direct-port and AXI-Lite headers expose different interfaces. Compile each test with its matching source.

## D8 contract

The host writes one six-word row per active slot in the order `id, iq, we, we_ref, ct, st`. These are d/q currents, electrical speed, target electrical speed and the cosine and sine of the electrical angle. The eight parameter words are `ARD, ARQ, AW, BIQ, DTL, KVD, KVQ, IMAX2`. Five shared weights are `KW12, KW3, KID, KSW, IDREF`. Use the setup in [replay.py](../pynq/replay.py) for the recorded Maxon test.

| D8 byte offset | Contents |
|---|---|
| 0x000 | START at bit 0, DONE at bit 1, IDLE at bit 2 |
| 0x010, 0x018 | Initial and returned indices. Four bytes per word, two words per array |
| 0x020, 0x040 | Five weights and eight binary32 output costs |
| 0x060, 0x068 | Active joint count and history reset flag |
| 0x100, 0x200 | 48 input words and 64 parameter words |

On reset, seed each active slot with a one-based index and process that same frame. Clear reset for the next update. Slot reuse across host calls requires the correct history for the newly assigned joint. Read the [generated header](../results/arty_z7_20/d8/xfcs_mpc_hw.h) for D8. Regenerate addresses for other buffer sizes.

At 100 MHz the period is 10 ns. The HLS initiation interval of a candidate loop describes the launch rate inside that loop. A full command takes many cycles, and a board measurement includes the host transactions identified in the [results guide](../results/).
