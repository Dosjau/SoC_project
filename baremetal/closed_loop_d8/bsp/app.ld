/* Application in DDR, above the 1 MB that the boot loader keeps for itself. */
_STACK_SIZE = 0x10000;
_HEAP_SIZE  = 0x10000;
_EXC_STACK_SIZE = 0x1000;

MEMORY { ddr : ORIGIN = 0x00100000, LENGTH = 0x1FF00000 }
ENTRY(_vector_table)

SECTIONS
{
  .text : {
    KEEP(*(.vectors)) *(.boot) *(.text .text.* .gnu.linkonce.t.*) *(.glue_7 .glue_7t) *(.vfp11_veneer)
  } > ddr
  .init : { KEEP(*(.init)) } > ddr
  .fini : { KEEP(*(.fini)) } > ddr
  .rodata : { *(.rodata .rodata.* .gnu.linkonce.r.*) } > ddr
  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > ddr
  __exidx_start = .;
  .ARM.exidx : { *(.ARM.exidx* .gnu.linkonce.armexidx.*) } > ddr
  __exidx_end = .;
  .preinit_array : { __preinit_array_start = .; KEEP(*(.preinit_array)) __preinit_array_end = .; } > ddr
  .init_array : {
    __init_array_start = .; KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)) __init_array_end = .;
  } > ddr
  .fini_array : {
    __fini_array_start = .; KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array)) __fini_array_end = .;
  } > ddr
  .mmu_tbl ALIGN(16384) : { *(.mmu_tbl) } > ddr
  .data ALIGN(64) : { *(.data .data.* .gnu.linkonce.d.*) *(.sdata .sdata.*) . = ALIGN(4); } > ddr
  .bss ALIGN(64) (NOLOAD) : {
    __sbss_start = .; __sbss_end = .;
    __bss_start = .; *(.bss .bss.* .gnu.linkonce.b.*) *(.sbss .sbss.*) *(COMMON) . = ALIGN(4); __bss_end = .;
  } > ddr
  .heap ALIGN(16) (NOLOAD) : {
    _heap = .; HeapBase = .; _heap_start = .; . += _HEAP_SIZE; _heap_end = .; HeapLimit = .;
  } > ddr
  .stack ALIGN(16) (NOLOAD) : {
    _stack_end = .;            . += _STACK_SIZE;     . = ALIGN(16); _stack = .; __stack = .;
    _irq_stack_end = .;        . += _EXC_STACK_SIZE; . = ALIGN(16); __irq_stack = .;
    _supervisor_stack_end = .; . += _EXC_STACK_SIZE; . = ALIGN(16); __supervisor_stack = .;
    _abort_stack_end = .;      . += _EXC_STACK_SIZE; . = ALIGN(16); __abort_stack = .;
    _fiq_stack_end = .;        . += _EXC_STACK_SIZE; . = ALIGN(16); __fiq_stack = .;
    _undef_stack_end = .;      . += _EXC_STACK_SIZE; . = ALIGN(16); __undef_stack = .;
  } > ddr
  _end = .; end = .;
}
