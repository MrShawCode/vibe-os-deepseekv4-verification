/*
 * MyVibeOS User Program Linker Script
 */

OUTPUT_ARCH("riscv")
ENTRY(_start)

SECTIONS
{
    . = 0x10000;

    .text : { *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    .bss : {
        *(.bss .bss.*)
        *(COMMON)
        /* 8 KB stack immediately after BSS, within LOAD segment */
        . = ALIGN(16);
        . += 0x2000;
        _stack_top = .;
    }
}
