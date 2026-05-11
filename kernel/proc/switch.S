/*
 * MyVibeOS Context Switch Trampoline
 *
 * switch_to_user(user_entry, user_stack, kctx_ptr)
 *   a0 = user entry point (virtual address)
 *   a1 = user stack pointer
 *   a2 = pointer to kernel context save area (struct trap_frame)
 *
 * Saves callee-saved kernel registers and does sret to U-mode.
 */

.section .text
.globl switch_to_user
.align 4
switch_to_user:
    /*
     * Save kernel callee-saved registers into kctx (struct trap_frame).
     * Offsets match struct trap_frame layout.
     *
     * CRITICAL: disable compressed instructions.  The assembler
     * incorrectly maps sd sX, N*8(a2) to c.sd which uses sX as
     * the base register instead of a2.
     */
    .option push
    .option norvc
    sd   sp,  1*8(a2)       /* x2  — kernel sp */
    sd   ra,  0*8(a2)       /* x1  — return address */
    sd   gp,  2*8(a2)       /* x3  */
    sd   tp,  3*8(a2)       /* x4  */
    sd   s0,  7*8(a2)       /* x8  */
    sd   s1,  8*8(a2)       /* x9  */
    sd   s2, 17*8(a2)       /* x18 */
    sd   s3, 18*8(a2)       /* x19 */
    sd   s4, 19*8(a2)       /* x20 */
    sd   s5, 20*8(a2)       /* x21 */
    sd   s6, 21*8(a2)       /* x22 */
    sd   s7, 22*8(a2)       /* x23 */
    sd   s8, 23*8(a2)       /* x24 */
    sd   s9, 24*8(a2)       /* x25 */
    sd   s10,25*8(a2)       /* x26 */
    sd   s11,26*8(a2)       /* x27 */

    /* Save kernel sepc (return address) and sstatus */
    mv    t0, ra
    sd    t0, 31*8(a2)      /* sepc = ra (return to caller) */
    csrr  t0, sstatus
    sd    t0, 32*8(a2)      /* kernel sstatus */
    .option pop

    /* --- Switch to user mode --- */

    /* Set user entry point */
    csrw  sepc, a0

    /* Set user stack */
    mv    sp, a1

    /* Clear SPP in sstatus (bit 8) so sret goes to U-mode */
    li    t0, 0x100
    csrr  t1, sstatus
    not   t0, t0
    and   t1, t1, t0
    csrw  sstatus, t1

    /* Flush TLB to ensure new user mappings are visible */
    sfence.vma

    /* Enter user mode */
    sret

/*
 * set_sscratch(addr) — write addr to sscratch CSR.
 * Provided as a separate function to avoid compiler register
 * allocation bugs with inline assembly.
 */
.globl set_sscratch
.align 4
set_sscratch:
    csrw sscratch, a0
    ret
