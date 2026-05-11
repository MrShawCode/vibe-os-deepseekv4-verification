/*
 * MyVibeOS Timer Queue Implementation
 */

#include "proc.h"
#include "timerq.h"
#include "sched.h"
#include "../log.h"
#include "../debug.h"

static struct proc *tq_head = NULL;

void timerq_add(struct proc *p)
{
    p->tq_next = NULL;

    if (!tq_head || p->wakeup_tick < tq_head->wakeup_tick) {
        p->tq_next = tq_head;
        tq_head = p;
        return;
    }

    struct proc *cur = tq_head;
    while (cur->tq_next && cur->tq_next->wakeup_tick <= p->wakeup_tick)
        cur = cur->tq_next;
    p->tq_next = cur->tq_next;
    cur->tq_next = p;
}

void timerq_remove(struct proc *p)
{
    if (!tq_head) return;
    if (tq_head == p) {
        tq_head = p->tq_next;
        p->tq_next = NULL;
        return;
    }
    struct proc *cur = tq_head;
    while (cur->tq_next && cur->tq_next != p)
        cur = cur->tq_next;
    if (cur->tq_next) {
        cur->tq_next = p->tq_next;
        p->tq_next = NULL;
    }
}

void timerq_check(int current_tick)
{
    while (tq_head && tq_head->wakeup_tick <= current_tick) {
        struct proc *p = tq_head;
        tq_head = p->tq_next;
        p->tq_next = NULL;

        if (p->state == PROC_BLOCKED) {
            p->state = PROC_READY;
            sched_enqueue(p);
        }
    }
}

void timerq_dump(int current_tick)
{
    struct proc *p = tq_head;
    int count = 0;

    kprintf("\n--- Timer Queue ---\n");
    if (!p) {
        kprintf("  (empty)\n");
    } else {
        kprintf("  pid   name       wakeup_tick  remaining (ticks)\n");
        while (p && count < 64) {
            int rem = p->wakeup_tick - current_tick;
            if (rem < 0) rem = 0;
            kprintf("  %-5d %-10s %-12d %d\n",
                    p->pid, p->name, p->wakeup_tick, rem);
            p = p->tq_next;
            count++;
        }
    }
    kprintf("--------------------\n\n");
}
