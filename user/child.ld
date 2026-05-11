/*
 * MyVibeOS Child Program Linker Script
 * Uses a different base address so child programs don't
 * overwrite the shell's pages.
 */

OUTPUT_ARCH("riscv")
ENTRY(_start)

SECTIONS
{
    . = 0x20000;

    .text : { *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    .bss : {
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(16);
        . += 0x2000;
        _stack_top = .;
    }
}
