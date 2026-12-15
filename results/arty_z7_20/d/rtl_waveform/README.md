# Architecture D waveform in Vivado XSim

Open `slide9_d.wdb` and then `transaction_1.wcfg` from the same directory in Vivado 2022.1.2. The trace shows testbench transaction 0 with four active joints and reset asserted. Each cycle is 10 ns. The recorded values are also in [the VCD](slide9.vcd).

| Event | Absolute time | Cycles after the rise of ap_start |
|---|---:|---:|
| ap_start rises | 7.805 µs | 0 |
| First valid switching index, idx_out_we0 = 1 and idx_out_d0 = 2 | 17.535 µs | 973 |
| ap_done rises | 27.235 µs | 1,943 |

The cursor in the [screenshot](xsim_waveform.png) is at 17.540 µs, within the first valid window. The output RAM samples the index on the next rising edge at 17.545 µs. The four indices are 2, 5, 7 and 8.

The [co-simulation report](result.transaction.rpt) times the testbench transaction including AXI-Lite input writes and output readback. It records 2,804 cycles for this call and 2,595–2,804 across all 11 calls. Those endpoints differ from the internal ap_start and ap_done edges above.
