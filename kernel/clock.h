/*
 * MyVibeOS Clock Subsystem (SBI Timer)
 *
 * Uses the SBI TIME extension to program the per-hart stimecmp
 * register in M-mode, generating Supervisor Timer Interrupts.
 *
 * Clock interval: TICK_INTERVAL = 1,000,000 time units.
 * (at 10 MHz this gives ~10 ticks per second)
 */

#ifndef _CLOCK_H
#define _CLOCK_H

#define TICK_INTERVAL 1000000UL

void clock_init(void);
void clock_handler(int irq);
unsigned long clock_get_ticks(void);
void clock_dump_info(void);

#endif /* _CLOCK_H */
