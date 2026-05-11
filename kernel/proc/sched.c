/*
 * MyVibeOS Preemptive Round-Robin Scheduler
 *
 * Time slice: 1 tick (100 ms @ 10 MHz TICK_INTERVAL).
 */

#include "sched.h"
#include "../trap/trap.h"
#include "../log.h"
#include "../debug.h"
#include "../hal/console.h"

/* --- Idle --- */
static struct proc idle_proc;
static unsigned long idle_stack[512] __attribute__((aligned(16))); /* 4 KB dedicated idle stack */

/* --- Ready queue (circular) --- */
static struct proc *ready_head = NULL;

/* --- Current process --- */
static struct proc *current_proc = NULL;

/* --- Time slice tracking --- */
#define TIME_SLICE_TICKS  1        /* 1 tick = ~100 ms */
static int  current_ticks  = 0;   /* ticks used by current process */
static int  total_ticks    = 0;   /* total ticks since boot */
static int  total_switches = 0;   /* total context switches */

/* --- Debug output limiter --- */
#define SCHED_DEBUG_MAX  0   /* disabled per 5.4 */
static int sched_debug_count = 0;

/* Forward */
static void sched_switch_to(struct proc *next, struct trap_frame *tf);

/* --- Idle loop --- */

__attribute__((noreturn))
static void idle_loop(void)
{
    for (;;) {
        __asm__ volatile ("wfi");
    }
}

/* --- Public API --- */

void sched_init(void)
{
    idle_proc.pid   = PID_IDLE;
    idle_proc.state = PROC_READY;
    idle_proc.name[0] = 'i'; idle_proc.name[1] = 'd';
    idle_proc.name[2] = 'l'; idle_proc.name[3] = 'e';
    idle_proc.name[4] = '\0';
    idle_proc.next  = &idle_proc;
    current_proc    = &idle_proc;
    current_ticks   = 0;
    total_ticks     = 0;
    total_switches  = 0;

    kprintf("  Scheduler initialized (round-robin, %d-ms time slice)\n",
            100 * TIME_SLICE_TICKS);
}

void sched_block(struct trap_frame *tf)
{
    if (current_proc == &idle_proc) return;

    /* Save context, do NOT re-enqueue (process is already BLOCKED) */
    current_proc->saved_tf = *tf;
    current_ticks = 0;

    struct proc *next = &idle_proc;
    if (ready_head) {
        while (ready_head && ready_head->state != PROC_READY)
            ready_head = ready_head->next;
        if (ready_head) {
            next = ready_head;
            ready_head = ready_head->next;
        }
    }

    total_switches++;
    sched_switch_to(next, tf);
}

void sched_yield(struct trap_frame *tf)
{
    if (current_proc == &idle_proc) return;

    /* Save, re-enqueue, pick next */
    current_proc->saved_tf = *tf;
    sched_enqueue(current_proc);
    current_ticks = 0;

    struct proc *next = ready_head;
    if (next) {
        ready_head = ready_head->next;
    } else {
        next = &idle_proc;
    }

    total_switches++;
    sched_switch_to(next, tf);
}

void sched_tick(void)
{
    total_ticks++;
    if (current_proc != &idle_proc)
        current_ticks++;

    /*
     * Skip stale/zombie entries in ready queue.
     */
    while (ready_head && ready_head->state != PROC_READY &&
           ready_head->state != PROC_RUNNING) {
        struct proc *stale = ready_head;
        ready_head = ready_head->next;
        if (ready_head == stale) { ready_head = NULL; break; }
    }

    int should_switch = 0;
    if (current_proc == &idle_proc && ready_head) {
        should_switch = 1;
    } else if (current_proc != &idle_proc &&
               current_ticks >= TIME_SLICE_TICKS) {
        should_switch = 1;
        extern struct trap_frame tf_area;
        current_proc->saved_tf = tf_area;
        sched_enqueue(current_proc);
    }

    if (!should_switch) return;

    struct proc *next;
    if (ready_head) {
        next = ready_head;
        ready_head = ready_head->next;
    } else {
        next = &idle_proc;
    }

    current_ticks = 0;
    total_switches++;

    if (sched_debug_count < SCHED_DEBUG_MAX) {
        kprintf("[sched#%d] switch: pid %d -> pid %d (tick %d)\n",
                total_switches,
                current_proc->pid, next->pid, total_ticks);
        sched_debug_count++;
    }

    extern struct trap_frame tf_area;
    sched_switch_to(next, &tf_area);
}

void sched_enqueue(struct proc *p)
{
    p->next = NULL;
    if (!ready_head) {
        ready_head = p;
    } else {
        struct proc *tail = ready_head;
        while (tail->next) tail = tail->next;
        tail->next = p;
    }
}

void sched_ps(void)
{
    struct proc *p;
    int count = 0;

    kprintf("\n--- Process List ---\n");
    kprintf("  pid %d  %s  %s\n",
            idle_proc.pid,
            (current_proc == &idle_proc) ? "RUNNING" : "READY",
            idle_proc.name);

    if (ready_head) {
        p = ready_head;
        do {
            const char *st = (current_proc == p) ? "RUNNING" : "READY";
            kprintf("  pid %d  %s  %s\n", p->pid, st, p->name);
            count++;
            p = p->next;
        } while (p != ready_head && count < MAX_PROCS);
    }

    int i;
    for (i = 0; i < 3; i++) {
        struct proc *tp = proc_find(i + 1);
        if (tp && tp->state != PROC_UNUSED && tp->state != PROC_READY
               && tp->state != PROC_RUNNING) {
            const char *st = "?";
            if (tp->state == PROC_EMBRYO) st = "EMBRYO";
            if (tp->state == PROC_ZOMBIE) st = "ZOMBIE";
            if (tp->state == PROC_BLOCKED) st = "BLOCKED";
            kprintf("  pid %d  %s  %s\n", tp->pid, st, tp->name);
        }
    }
    kprintf("----------------------\n\n");
}

void sched_info(void)
{
    kprintf("\n--- Scheduler Info ---\n");
    kprintf("Algorithm       : round-robin (preemptive)\n");
    kprintf("Time slice      : %d ms (%d tick(s))\n",
            100 * TIME_SLICE_TICKS, TIME_SLICE_TICKS);
    kprintf("Total ticks     : %d\n", total_ticks);
    kprintf("Total switches  : %d\n", total_switches);
    kprintf("Debug remaining : %d\n",
            SCHED_DEBUG_MAX - sched_debug_count);
    kprintf("Current process : pid %d (%s)\n",
            current_proc->pid, current_proc->name);
    kprintf("Ready queue     : %s\n", ready_head ? "non-empty" : "empty");
    kprintf("----------------------\n\n");
}

struct proc *sched_current(void)     { return current_proc; }

void sched_set_current(struct proc *p)
{
    if (p) { current_proc = p; p->state = PROC_RUNNING; current_ticks = 0; }
}

void sched_remove(struct proc *p)
{
    if (!ready_head || !p) return;
    if (ready_head == p) {
        ready_head = p->next;
        p->next = NULL;
        return;
    }
    struct proc *prev = ready_head;
    while (prev->next && prev->next != p) prev = prev->next;
    if (prev->next) {
        prev->next = p->next;
        p->next = NULL;
    }
}

void sched_reset_to_idle(void)
{
    current_proc  = &idle_proc;
    current_ticks = 0;
}

/* --- Internal --- */

static void sched_switch_to(struct proc *next, struct trap_frame *tf)
{
    if (next == &idle_proc) {
        tf->sepc    = (unsigned long)idle_loop;
        /* SPP=1 (S-mode), SPIE=1 (enable IRQs after sret) */
        tf->sstatus = (tf->sstatus & ~0x100UL) | (1UL << 8) | (1UL << 5);
        /* Use dedicated idle stack, not shared kernel stack */
        tf->sp      = (unsigned long)&idle_stack[512];
        current_proc = &idle_proc;
    } else {
        *tf = next->saved_tf;
        next->state = PROC_RUNNING;
        current_proc = next;
    }
}
