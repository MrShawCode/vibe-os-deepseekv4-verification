/*
 * MyVibeOS Linker Script
 * Target: QEMU riscv64 virt (OpenSBI + S-mode kernel)
 *
 * Key symbols exported to kernel:
 *   _bss_start, _bss_end  - BSS section bounds (for zeroing in boot)
 *   _stack_top            - Top of initial kernel stack
 *   _kernel_start         - Kernel image start
 *   _kernel_end           - Kernel image end
 */

OUTPUT_ARCH("riscv")
ENTRY(_start)

SECTIONS
{
    /* Kernel loaded at 0x80200000 by OpenSBI (typical for QEMU virt) */
    . = 0x80200000;

    _kernel_start = .;

    /* Boot section: must be first for entry point */
    .text.boot : {
        *(.text.boot)
    }

    /* Main code section */
    .text : {
        *(.text .text.*)
    }

    /* Read-only data */
    .rodata : {
        *(.rodata .rodata.*)
    }

    /* Initialized data */
    .data : {
        *(.data .data.*)
    }

    /* BSS: uninitialized data, must be zeroed at boot */
    .bss : {
        _bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(8);
        _bss_end = .;
    }

    /* Stack grows downward from here */
    . = ALIGN(16);
    . += 0x10000;            /* 64KB initial stack */
    _stack_top = .;

    _kernel_end = .;
}
