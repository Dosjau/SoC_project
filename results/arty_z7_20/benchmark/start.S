    .syntax unified
    .arch armv7-a
    .arm
    .section .text.start,"ax",%progbits
    .global _start
    .global benchmark_halt

_start:
    cpsid   if
    ldr     sp, =__stack_top  @ Host verified this executable OCM scratch.
    dsb     sy
    mov     r1, #0            @ Preserve the active joint count in r0.
    mcr     p15, 0, r1, c7, c5, 0
    isb
    bl      run_benchmark
    bl      publish_result
benchmark_halt:
    b       benchmark_halt
