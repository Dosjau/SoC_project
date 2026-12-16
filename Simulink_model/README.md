# Maxon reference model

Dayana Khegay prepared the reference plant and controller. The model uses a 48 V DC bus, seven pole pairs, 0.5 ohm stator resistance, 0.45 mH inductance on each axis and a 20 A current threshold.

1. In MATLAB, change to this directory. Use a session where clearing workspace variables is acceptable. [PMSMpara.m](PMSMpara.m) starts with `clear` and defines the motor and sampling parameters.
2. Run `PMSMpara`, then `open_system('Maxom_fcs_noncascaded.slx')`. The spelling “Maxom” matches the [model filename](Maxom_fcs_noncascaded.slx). Use Simulink with the model's Simscape Electrical dependencies.
3. Check that the control period is 1/32,000 s before comparing trajectories. The recorded [Maxon CSV](../traces/maxon_repeat.csv) is sufficient for all host replay tests. No MATLAB installation is needed for those checks.

The C motor model advances the plant under the applied gate command. The controller's shorter predictive recurrence evaluates candidate sequences. They have different roles. Replaying a trace tests controller decisions. Feeding commands back to the plant tests trajectory evolution.
