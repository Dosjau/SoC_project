# Related Work

FPGA implementations of finite-control-set model predictive control (FCS-MPC)
trade computation latency for hardware resources. Wendel et al. [1] used
resource sharing to implement exhaustive search for a permanent-magnet
synchronous motor (PMSM) drive. On Zynq-7000, Zafra et al. [2] reduced
inverter-controller computation time from 400 to 50 ns by evaluating candidates
in parallel, increasing DSP usage from 70 to 200 slices. Wendel et al. [3]
reported 4.18 µs for a two-step flux-linkage-based PMSM current controller on
the XC7Z020, using 39,776 LUTs as logic and 135 DSP slices. Dorfling et al. [4]
used nonrecursive fixed-point sphere decoding for a five-step horizon and
reported a 13.4 µs maximum in steady state with 87 DSP blocks.

We hold the three-step solver and FPGA constant and vary how the datapaths are
shared across joints. For four joints, moving from shared architecture C to
parallel architecture B lowered the median full-step latency from 43.160 to
15.468 µs and increased post-route LUT usage from 10,088 to 37,980. The D8
hybrid reused four datapaths across eight joints. Its maximum measured
mixed-input step was 30.680 µs against a 31.25 µs period. These Arty
measurements cover accelerator execution and the AXI-Lite input and output
transfers.
[Latency sweep](../results/arty_z7_20/benchmark/sweep/latency_sweep.md) ·
[Vivado resource reports](../results/arty_z7_20/README.md) ·
[D8 mixed-input test](../results/arty_z7_20/d8/mixed/README.md)

## References

1. S. Wendel, A. Dietz, and R. Kennel, “FPGA based finite-set model predictive
   current control for small PMSM drives with efficient resource streaming,”
   *IEEE PRECEDE*, pp. 66–71, 2017.
   [DOI](https://doi.org/10.1109/PRECEDE.2017.8071270)
2. E. Zafra et al., “Efficient FPSoC Prototyping of FCS-MPC for Three-Phase
   Voltage Source Inverters,” *Energies*, vol. 13, no. 5, Art. 1074, 2020.
   [Article and tables](https://www.mdpi.com/1996-1073/13/5/1074)
3. S. Wendel, P. Karamanakos, P. Gebhardt, A. Dietz, and R. Kennel,
   “Flux Linkage-Based Direct Model Predictive Current Control for Synchronous
   Machines,” *IEEE Transactions on Power Electronics*, vol. 36, no. 12,
   pp. 14237–14256, 2021.
   [DOI](https://doi.org/10.1109/TPEL.2021.3083657) ·
   [Open manuscript](https://trepo.tuni.fi/bitstream/handle/10024/219772/PELS_Journal_2020_Final.pdf?isAllowed=y&sequence=1)
4. T. Dorfling, T. Mouton, T. Geyer, and P. Karamanakos, “Long-Horizon
   Finite-Control-Set Model Predictive Control With Nonrecursive Sphere
   Decoding on an FPGA,” *IEEE Transactions on Power Electronics*, vol. 35,
   no. 7, pp. 7520–7531, 2020.
   [DOI](https://doi.org/10.1109/TPEL.2019.2956213) ·
   [Open manuscript](https://www.tobiasgeyer.org/DMGK19_NonRecursiveSphDecoding.pdf)
