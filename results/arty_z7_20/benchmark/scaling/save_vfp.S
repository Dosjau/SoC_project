    .syntax unified
    .arch armv7-a
    .fpu neon
    .arm
    .text
    .global run_benchmark
    .type run_benchmark, %function

run_benchmark:
    push    {r4-r6, lr}
    mrc     p15, 0, r4, c1, c0, 2   @ Save CPACR and grant CP10/CP11 access.
    orr     r1, r4, #0x00f00000
    bic     r1, r1, #0xc0000000     @ Enable the upper D registers and NEON.
    mcr     p15, 0, r1, c1, c0, 2
    isb
    vmrs    r5, fpexc
    orr     r1, r5, #0x40000000
    vmsr    fpexc, r1
    vmrs    r6, fpscr
    vpush   {d0-d15}
    vpush   {d16-d31}
    mov     r1, #0
    vmsr    fpscr, r1
    bl      run_scale
    vpop    {d16-d31}
    vpop    {d0-d15}
    vmsr    fpscr, r6
    vmsr    fpexc, r5
    mcr     p15, 0, r4, c1, c0, 2
    isb
    pop     {r4-r6, pc}
