ENTRY(_start)
PHDRS
{
    code PT_LOAD FLAGS(5);
    result PT_LOAD FLAGS(6);
}
SECTIONS
{
    . = 0xffff1000;
    .text : { KEEP(*(.text.start)) *(.text*) *(.rodata*) } :code
    ASSERT(. <= 0xffff6000, "benchmark code or vectors exceed their OCM window")
    . = 0xffff6000;
    .results (NOLOAD) : { KEEP(*(.results)) } :result
    .bss (NOLOAD) : { *(.bss*) *(COMMON) } :result
    ASSERT(. <= 0xffffb000, "benchmark results overlap the stack")
    __stack_top = 0xffffc000;
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) *(.note.gnu.build-id) }
}
