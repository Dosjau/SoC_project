# ARM software and motor model

Eskil Troneng implemented [motor.h](motor.h) and [motor.c](motor.c). Use one `MotorState` per joint. Initialize the shared `MotorParameters` and each motor, call `calculate_voltages` with the packed inverter bits, then call `motor_step` with the load torque and time step. The plant updates d/q currents, electrical speed and angle.

| Controller index | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| Inverter bits ABC | 000 | 100 | 110 | 010 | 011 | 001 | 101 | 111 |

The index is one-based. Passing the index directly as a gate code would apply the wrong voltage. Both feedback programs perform this translation.

[main.c](../main.c) and the [Makefile](../Makefile) are the early motor integration example. From the project root, `gcc main.c arm/motor.c -o motor_example -lm` builds it without replacing the historical `main` executable in Git.

## Controller experiments

- Even Malvik Fjeldstad's [architecture A test](arch_a_test/) measures the software solver on ARM Linux using replayed inputs.
- The [paired sweep](../results/arty_z7_20/benchmark/scaling/) compares one thread with calls to D8 for 1–32 joints. The [large ARM benchmark](../results/arty_z7_20/capacity/arm/) supplies the CPU side of the Linux comparison.
- [PYNQ standalone](../results/pynq_z1/closed_loop_d8/) uses this plant in a 10,000-step feedback experiment. [PYNQ Linux](../pynq/closed_loop_d8/) supplies a separate comparison between software and hardware controllers.
