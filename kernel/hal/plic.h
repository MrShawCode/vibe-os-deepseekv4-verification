/*
 * MyVibeOS RISC-V PLIC (Platform-Level Interrupt Controller)
 *
 * Platform-specific layer for external interrupt control.
 * QEMU riscv64 virt machine: PLIC @ 0x0c000000, 53 sources.
 *
 * This layer is responsible ONLY for external device interrupts.
 * Timer interrupts go through SBI timer, not through PLIC.
 */

#ifndef _PLIC_H
#define _PLIC_H

/* PLIC base address for QEMU riscv64 virt */
#define PLIC_BASE            0x0c000000UL

/* Register block offsets (byte addresses) */
#define PLIC_PRIO_BASE       0x000000UL   /* Source priorities (1-53) */
#define PLIC_PEND_BASE       0x001000UL   /* Pending bits */
#define PLIC_ENABLE_BASE     0x002000UL   /* Enable bits per context */
#define PLIC_ENABLE_STRIDE   0x80UL
#define PLIC_CTX_BASE        0x200000UL   /* Per-context threshold + claim */
#define PLIC_CTX_STRIDE      0x1000UL

#define PLIC_THRESH_OFF      0x0UL
#define PLIC_CLAIM_OFF       0x4UL

/* Hart 0 S-mode → PLIC context 1 */
#define PLIC_CTX_H0_S        1

#define PLIC_NUM_SOURCES     53

/* Public API */
void plic_init(void);

/* Enable / disable a specific IRQ source at PLIC level (irq in 1..53) */
void plic_enable_irq(int irq);
void plic_disable_irq(int irq);

/* Claim an interrupt — returns IRQ number (0 if none pending) */
int  plic_claim(void);

/* Signal completion of a claimed interrupt */
void plic_complete(int irq);

#endif /* _PLIC_H */
