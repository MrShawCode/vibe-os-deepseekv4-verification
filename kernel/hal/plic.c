/*
 * MyVibeOS PLIC Driver
 *
 * Manages external interrupts through the RISC-V PLIC.
 * All access is via MMIO (pointers to physical addresses).
 */

#include "plic.h"
#include "../log.h"

/* PLIC MMIO base as volatile pointer */
#define PLIC_REG(offset) \
    (*(volatile unsigned int *)((unsigned long)PLIC_BASE + (unsigned long)(offset)))

void plic_init(void)
{
    int ctx = PLIC_CTX_H0_S;
    int i;

    /* Disable all interrupt sources */
    for (i = 0; i < (PLIC_NUM_SOURCES + 31) / 32; i++) {
        unsigned long off = PLIC_ENABLE_BASE + ctx * PLIC_ENABLE_STRIDE + i * 4;
        PLIC_REG(off) = 0;
    }

    /* Set priority threshold to 0 (accept all priority levels) */
    unsigned long thresh_off = PLIC_CTX_BASE + ctx * PLIC_CTX_STRIDE + PLIC_THRESH_OFF;
    PLIC_REG(thresh_off) = 0;

    kprintf("  PLIC initialized (base 0x%lx, ctx %d, %d sources)\n",
            PLIC_BASE, ctx, PLIC_NUM_SOURCES);
}

void plic_enable_irq(int irq)
{
    if (irq < 1 || irq > PLIC_NUM_SOURCES) return;
    int ctx = PLIC_CTX_H0_S;
    unsigned long off = PLIC_ENABLE_BASE + ctx * PLIC_ENABLE_STRIDE + (unsigned long)(irq / 32) * 4;
    PLIC_REG(off) |= (1U << (irq % 32));
}

void plic_disable_irq(int irq)
{
    if (irq < 1 || irq > PLIC_NUM_SOURCES) return;
    int ctx = PLIC_CTX_H0_S;
    unsigned long off = PLIC_ENABLE_BASE + ctx * PLIC_ENABLE_STRIDE + (unsigned long)(irq / 32) * 4;
    PLIC_REG(off) &= ~(1U << (irq % 32));
}

int plic_claim(void)
{
    int ctx = PLIC_CTX_H0_S;
    unsigned long off = PLIC_CTX_BASE + ctx * PLIC_CTX_STRIDE + PLIC_CLAIM_OFF;
    return (int)PLIC_REG(off);
}

void plic_complete(int irq)
{
    int ctx = PLIC_CTX_H0_S;
    unsigned long off = PLIC_CTX_BASE + ctx * PLIC_CTX_STRIDE + PLIC_CLAIM_OFF;
    PLIC_REG(off) = (unsigned int)irq;
}
