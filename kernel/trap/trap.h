/*
 * MyVibeOS Trap Framework
 *
 * Trap frame structure and dispatcher declarations.
 * All traps (sync exceptions, timer IRQ, external IRQ) enter through
 * the unified assembly entry in entry.S and are dispatched here.
 */

#ifndef _TRAP_H
#define _TRAP_H

#ifndef __ASSEMBLER__

/* Trap frame: saved on stack by entry.S, consumed by trap_handler() */
struct trap_frame {
    /* General-purpose registers */
    unsigned long ra;       /*  0: x1  */
    unsigned long sp;       /*  1: x2  */
    unsigned long gp;       /*  2: x3  */
    unsigned long tp;       /*  3: x4  */
    unsigned long t0;       /*  4: x5  */
    unsigned long t1;       /*  5: x6  */
    unsigned long t2;       /*  6: x7  */
    unsigned long s0;       /*  7: x8  */
    unsigned long s1;       /*  8: x9  */
    unsigned long a0;       /*  9: x10 */
    unsigned long a1;       /* 10: x11 */
    unsigned long a2;       /* 11: x12 */
    unsigned long a3;       /* 12: x13 */
    unsigned long a4;       /* 13: x14 */
    unsigned long a5;       /* 14: x15 */
    unsigned long a6;       /* 15: x16 */
    unsigned long a7;       /* 16: x17 */
    unsigned long s2;       /* 17: x18 */
    unsigned long s3;       /* 18: x19 */
    unsigned long s4;       /* 19: x20 */
    unsigned long s5;       /* 20: x21 */
    unsigned long s6;       /* 21: x22 */
    unsigned long s7;       /* 22: x23 */
    unsigned long s8;       /* 23: x24 */
    unsigned long s9;       /* 24: x25 */
    unsigned long s10;      /* 25: x26 */
    unsigned long s11;      /* 26: x27 */
    unsigned long t3;       /* 27: x28 */
    unsigned long t4;       /* 28: x29 */
    unsigned long t5;       /* 29: x30 */
    unsigned long t6;       /* 30: x31 */

    /* Key CSRs captured at trap entry */
    unsigned long sepc;     /* 31 */
    unsigned long sstatus;  /* 32 */
    unsigned long scause;   /* 33 */
    unsigned long stval;    /* 34 */
};

void trap_init(void);
void trap_handler(struct trap_frame *tf);

#endif /* __ASSEMBLER__ */

#endif /* _TRAP_H */
