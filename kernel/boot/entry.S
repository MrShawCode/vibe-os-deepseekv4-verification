/*
 * MyVibeOS Boot Entry (RISC-V Assembly)
 *
 * OpenSBI passes:
 *   a0 = hartid (hardware thread ID)
 *   a1 = DTB address (device tree blob physical address)
 *
 * Responsibilities:
 *   1. Save hartid and DTB address
 *   2. Set up initial kernel stack
 *   3. Clear .bss section
 *   4. Jump to kernel_main(hartid, dtb_addr)
 */

.section .text.boot
.globl _start

_start:
    /* Save hartid and DTB address */
    mv   s0, a0          /* s0 = hartid */
    mv   s1, a1          /* s1 = DTB address */

    /* Set up stack pointer */
    la   sp, _stack_top

    /* Clear BSS section */
    la   t0, _bss_start
    la   t1, _bss_end

1:
    bge  t0, t1, 2f
    sd   zero, 0(t0)
    addi t0, t0, 8
    j    1b

2:
    /* Pass hartid and DTB address to kernel_main */
    mv   a0, s0          /* arg0 = hartid */
    mv   a1, s1          /* arg1 = DTB address */
    call kernel_main

    /* kernel_main should not return; if it does, loop forever */
halt_loop:
    wfi
    j    halt_loop
