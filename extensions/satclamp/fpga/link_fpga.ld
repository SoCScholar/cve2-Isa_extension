/* Linker script: 8 KiB RAM at 0x0. Vector table at 0x0 (32 entries), boot address 0x80 (mtvec resets to 0x80, so _start sits there). */
OUTPUT_ARCH(riscv)
ENTRY(_start)
MEMORY { RAM (rwx) : ORIGIN = 0x00000000, LENGTH = 8K }
SECTIONS
{
  .vectors 0x0 : { KEEP(*(.vectors)) } > RAM
  .text 0x80 : { *(.text.start) *(.text .text.*) } > RAM
  .rodata : { *(.rodata .rodata.* .srodata .srodata.*) } > RAM
  .data : ALIGN(4) { *(.data .data.* .sdata .sdata.*) } > RAM
  .bss  : ALIGN(4) { __bss_start = .; *(.bss .bss.* .sbss .sbss.* COMMON) . = ALIGN(4); __bss_end = .; } > RAM
  . = ALIGN(16);
  _end = .;
  __stack_top = ORIGIN(RAM) + LENGTH(RAM);
}
