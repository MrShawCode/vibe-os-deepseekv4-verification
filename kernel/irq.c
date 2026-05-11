/*
 * MyVibeOS Generic IRQ Layer Implementation
 */

#include "irq.h"
#include "hal/plic.h"
#include "log.h"
#include "debug.h"

static irq_handler_t handlers[MAX_IRQ_HANDLERS];
static int irq_enabled_bits[MAX_IRQ_HANDLERS];

void irq_init(void)
{
    int i;
    for (i = 0; i < MAX_IRQ_HANDLERS; i++) {
        handlers[i] = NULL;
        irq_enabled_bits[i] = 0;
    }
    plic_init();
    kprintf("  IRQ subsystem initialized (%d slots)\n", MAX_IRQ_HANDLERS);
}

int irq_register(int irq, irq_handler_t handler)
{
    if (irq < 0 || irq >= MAX_IRQ_HANDLERS)
        return E_INVAL;
    handlers[irq] = handler;
    return E_OK;
}

void irq_enable(int irq)
{
    if (irq < 0 || irq >= MAX_IRQ_HANDLERS) return;
    irq_enabled_bits[irq] = 1;
    /* Only call PLIC for actual external IRQ sources (not timer/ext aliases) */
    if (irq >= 1 && irq <= PLIC_NUM_SOURCES &&
        irq != IRQ_TIMER && irq != IRQ_EXTERNAL) {
        plic_enable_irq(irq);
    }
}

void irq_disable(int irq)
{
    if (irq < 0 || irq >= MAX_IRQ_HANDLERS) return;
    irq_enabled_bits[irq] = 0;
    if (irq >= 1 && irq <= PLIC_NUM_SOURCES &&
        irq != IRQ_TIMER && irq != IRQ_EXTERNAL) {
        plic_disable_irq(irq);
    }
}

int irq_claim(void)
{
    return plic_claim();
}

void irq_complete(int irq)
{
    if (irq >= 1 && irq <= PLIC_NUM_SOURCES) {
        plic_complete(irq);
    }
}

void irq_dispatch(int irq)
{
    if (irq >= 0 && irq < MAX_IRQ_HANDLERS && handlers[irq]) {
        handlers[irq](irq);
    } else {
        kprintf("[IRQ] Spurious IRQ %d (no handler registered)\n", irq);
    }
}

void irq_dump_info(void)
{
    int i;
    int found = 0;

    kprintf("\n--- IRQ Status ---\n");
    kprintf("Controller   : RISC-V PLIC @ 0x%lx\n", (unsigned long)PLIC_BASE);
    kprintf("PLIC context : Hart 0 S-mode (ctx %d), %d sources\n",
            PLIC_CTX_H0_S, PLIC_NUM_SOURCES);

    kprintf("Registered handlers:\n");
    for (i = 0; i < MAX_IRQ_HANDLERS; i++) {
        if (handlers[i]) {
            const char *desc = "device";
            if (i == IRQ_TIMER)     desc = "Timer (SBI)";
            if (i == IRQ_EXTERNAL)  desc = "External (PLIC proxy)";
            kprintf("  IRQ %d : %s enabled=%d handler=0x%lx\n",
                    i, desc, irq_enabled_bits[i], (unsigned long)handlers[i]);
            found = 1;
        }
    }
    if (!found) {
        kprintf("  (none)\n");
    }
    kprintf("--------------------------\n\n");
}

void irq_enable_all(void)
{
    unsigned long sie_val;
    __asm__ volatile ("csrr %0, sie" : "=r"(sie_val));
    sie_val |= (1UL << IRQ_TIMER) | (1UL << IRQ_EXTERNAL);
    __asm__ volatile ("csrw sie, %0" :: "r"(sie_val));
    __asm__ volatile ("csrsi sstatus, 2");   /* set SIE bit */
    kprintf("  Interrupts enabled (sie=0x%lx, sstatus.SIE=1)\n", sie_val);
}
