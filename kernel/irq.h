/*
 * MyVibeOS Generic IRQ Layer
 *
 * Provides uniform IRQ registration, enable/disable, and dispatch
 * over the platform-specific PLIC.
 *
 * IRQ number space:
 *   IRQ 0      : reserved (PLIC sources start at 1)
 *   IRQ 1..53  : PLIC external device interrupt sources
 *   IRQ 5      : alias for Supervisor Timer IRQ (scause cause field)
 *   IRQ 9      : alias for Supervisor External IRQ (scause cause field)
 *
 * The timer IRQ is NOT a PLIC source; it uses SBI timer and is
 * dispatched directly from the trap handler.  It is listed here
 * for unified registration / status visibility.
 */

#ifndef _IRQ_H
#define _IRQ_H

/* scause cause-field aliases for interrupt types */
#define IRQ_TIMER    5       /* Supervisor Timer Interrupt */
#define IRQ_EXTERNAL 9       /* Supervisor External Interrupt */

/* Max number of registered handlers (exceeds PLIC_NUM_SOURCES for aliases) */
#define MAX_IRQ_HANDLERS 64

typedef void (*irq_handler_t)(int irq);

/* Lifecycle */
void irq_init(void);

/* Register a handler for a given IRQ number */
int  irq_register(int irq, irq_handler_t handler);

/* Enable / disable an IRQ at the platform (PLIC) level.
 * For IRQ_TIMER: updates sie.STIE. */
void irq_enable(int irq);
void irq_disable(int irq);

/* Claim the current external interrupt from PLIC. Returns IRQ number (0 if none). */
int  irq_claim(void);

/* Signal completion of an external interrupt to PLIC. */
void irq_complete(int irq);

/* Dispatch a registered handler for a given IRQ number. */
void irq_dispatch(int irq);

/* Print IRQ subsystem status (for irqstat shell command). */
void irq_dump_info(void);

/* Enable all interrupts globally (set sstatus.SIE and sie bits). */
void irq_enable_all(void);

#endif /* _IRQ_H */
