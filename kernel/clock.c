/*
 * MyVibeOS Clock Subsystem Implementation
 */

#include "clock.h"
#include "hal/sbi.h"
#include "irq.h"
#include "log.h"

static unsigned long tick_count  = 0;
static unsigned long last_time   = 0;
static unsigned long next_time   = 0;

/* Set the next timer event to current_time + TICK_INTERVAL */
static void clock_set_next(void)
{
    unsigned long current;
    __asm__ volatile ("csrr %0, time" : "=r"(current));
    last_time = current;
    next_time = current + TICK_INTERVAL;
    sbi_set_timer(next_time);
}

void clock_init(void)
{
    tick_count = 0;
    last_time  = 0;
    next_time  = 0;
    irq_register(IRQ_TIMER, clock_handler);
    irq_enable(IRQ_TIMER);
    clock_set_next();
    kprintf("  Clock initialized (TICK_INTERVAL = %lu time units)\n",
            (unsigned long)TICK_INTERVAL);
}

void clock_handler(int irq)
{
    (void)irq;
    tick_count++;
    clock_set_next();
}

unsigned long clock_get_ticks(void)
{
    return tick_count;
}

void clock_dump_info(void)
{
    unsigned long current;
    __asm__ volatile ("csrr %0, time" : "=r"(current));

    kprintf("\n--- Clock Status ---\n");
    kprintf("Tick interval  : %lu time units (~%lu Hz)\n",
            (unsigned long)TICK_INTERVAL,
            (unsigned long)(10000000 / TICK_INTERVAL));
    kprintf("Current ticks  : %lu\n", tick_count);
    kprintf("Current time   : %lu\n", current);
    kprintf("Last tick @    : %lu\n", last_time);
    kprintf("Next tick @    : %lu\n", next_time);
    kprintf("---------------------\n\n");
}
