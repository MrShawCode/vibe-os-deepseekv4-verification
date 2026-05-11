/*
 * MyVibeOS Unified Trap Entry (RISC-V Assembly)
 *   — sscratch-free version —
 *
 * Instead of relying on sscratch to hold the trap-frame base (which
 * was observed to be corrupted across U-mode context switches), we
 * load the trap-frame base from a global variable trap_frame_ptr
 * and save the original sp to a scratch global.
 *
 * stvec is set to direct mode pointing to _trap_entry.
 */

.section .text
.globl _trap_entry
.align 4
_trap_entry:
    /* --- Save original sp and get trap frame base --- */
    la    t0, trap_saved_sp
    sd    sp, 0(t0)              /* save original sp */
    la    sp, trap_frame_ptr
    ld    sp, 0(sp)              /* sp = trap frame base address */

    /*
     * Save all GPRs into the trap frame.
     *
     * CRITICAL: .option norvc — the assembler mis-compresses sd
     * instructions, using the wrong base register.
     */
    .option push
    .option norvc
    sd   ra,  0*8(sp)       /* x1  */
    /* x2 (sp) filled from trap_saved_sp below */
    sd   gp,  2*8(sp)       /* x3  */
    sd   tp,  3*8(sp)       /* x4  */
    sd   t0,  4*8(sp)       /* x5  */
    sd   t1,  5*8(sp)       /* x6  */
    sd   t2,  6*8(sp)       /* x7  */
    sd   s0,  7*8(sp)       /* x8  */
    sd   s1,  8*8(sp)       /* x9  */
    sd   a0,  9*8(sp)       /* x10 */
    sd   a1, 10*8(sp)       /* x11 */
    sd   a2, 11*8(sp)       /* x12 */
    sd   a3, 12*8(sp)       /* x13 */
    sd   a4, 13*8(sp)       /* x14 */
    sd   a5, 14*8(sp)       /* x15 */
    sd   a6, 15*8(sp)       /* x16 */
    sd   a7, 16*8(sp)       /* x17 */
    sd   s2, 17*8(sp)       /* x18 */
    sd   s3, 18*8(sp)       /* x19 */
    sd   s4, 19*8(sp)       /* x20 */
    sd   s5, 20*8(sp)       /* x21 */
    sd   s6, 21*8(sp)       /* x22 */
    sd   s7, 22*8(sp)       /* x23 */
    sd   s8, 23*8(sp)       /* x24 */
    sd   s9, 24*8(sp)       /* x25 */
    sd   s10,25*8(sp)       /* x26 */
    sd   s11,26*8(sp)       /* x27 */
    sd   t3, 27*8(sp)       /* x28 */
    sd   t4, 28*8(sp)       /* x29 */
    sd   t5, 29*8(sp)       /* x30 */
    sd   t6, 30*8(sp)       /* x31 */

    /* Fill original sp from the scratch global */
    la    t0, trap_saved_sp
    ld    t0, 0(t0)
    sd    t0, 1*8(sp)

    /* Capture key CSRs */
    csrr  t0, sepc
    sd    t0, 31*8(sp)
    csrr  t0, sstatus
    sd    t0, 32*8(sp)
    csrr  t0, scause
    sd    t0, 33*8(sp)
    csrr  t0, stval
    sd    t0, 34*8(sp)
    .option pop

    /*
     * Switch stack: determine the safe kernel sp to use.
     *
     * If we came from S-mode (sstatus.SPP == 1), the original sp
     * (just saved in tf.sp) is already a kernel stack — use it.
     *
     * If we came from U-mode (sstatus.SPP == 0), we cannot use the
     * user stack.  Load a known-good kernel sp from trap_kernel_sp.
     */
    csrr  t1, sstatus
    srli  t1, t1, 8
    andi  t1, t1, 1          /* t1 = SPP */
    bnez  t1, 2f             /* SPP=1 : kernel sp is fine */

    /* SPP=0 : load kernel emergency stack */
    la    t1, trap_kernel_sp
    ld    sp, 0(t1)
    j     3f

2:  /* SPP=1 : use the saved kernel sp */
    ld    sp, 1*8(sp)

3:
    addi  sp, sp, -256        /* make room for C handler's frame */

    /* Stash trap frame base on the kernel stack */
    mv    t0, sp              /* we need t0 = trap_frame_base but sp was
                                 just adjusted; reload from the global */
    la    t0, trap_frame_ptr
    ld    t0, 0(t0)           /* t0 = trap frame base */
    sd    t0, 0(sp)           /* stash */

    mv    a0, t0              /* arg0 = trap frame pointer */
    call  trap_handler

    /*
     * Retrieve trap frame base from global (stack stash may be
     * stale after nested context switches e.g. via exec).
     */
    la    t0, trap_frame_ptr
    ld    t0, 0(t0)           /* t0 = trap frame base */
    addi  sp, sp, 256
    mv    sp, t0              /* sp = trap frame base */

    /*
     * Restore CSRs.
     */
    .option push
    .option norvc
    ld    t0, 31*8(sp)
    csrw  sepc, t0
    ld    t0, 32*8(sp)
    csrw  sstatus, t0

    /*
     * Restore GPRs.
     */
    ld    ra,  0*8(sp)
    /* sp saved last */
    ld    gp,  2*8(sp)
    ld    tp,  3*8(sp)
    ld    t0,  4*8(sp)
    ld    t1,  5*8(sp)
    ld    t2,  6*8(sp)
    ld    s0,  7*8(sp)
    ld    s1,  8*8(sp)
    ld    a0,  9*8(sp)
    ld    a1, 10*8(sp)
    ld    a2, 11*8(sp)
    ld    a3, 12*8(sp)
    ld    a4, 13*8(sp)
    ld    a5, 14*8(sp)
    ld    a6, 15*8(sp)
    ld    a7, 16*8(sp)
    ld    s2, 17*8(sp)
    ld    s3, 18*8(sp)
    ld    s4, 19*8(sp)
    ld    s5, 20*8(sp)
    ld    s6, 21*8(sp)
    ld    s7, 22*8(sp)
    ld    s8, 23*8(sp)
    ld    s9, 24*8(sp)
    ld    s10,25*8(sp)
    ld    s11,26*8(sp)
    ld    t3, 27*8(sp)
    ld    t4, 28*8(sp)
    ld    t5, 29*8(sp)
    ld    t6, 30*8(sp)

    /* Restore sp last */
    ld    sp, 1*8(sp)
    .option pop

    sret
