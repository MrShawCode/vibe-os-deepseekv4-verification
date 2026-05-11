/*
 * MyVibeOS User Program Entry Point (crt0 equivalent)
 *
 * Sets up the user stack, calls main(), then exits via SYS_EXIT.
 * The kernel will map this code and jump to _start in U-mode.
 */

.section .text
.globl _start
.align 4
_start:
    /* Set up user stack pointer */
    la   sp, _stack_top

    /* Call the C main function */
    call main

    /* If main returns, exit with status 0 */
    li   a0, 0
    li   a7, 1           /* SYS_EXIT */
    ecall

    /* Should never reach here */
    j    .
