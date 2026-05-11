/*
 * MyVibeOS Counting Semaphore Implementation
 */

#include "sem.h"
#include "proc.h"
#include "sched.h"
#include "../trap/trap.h"
#include "../debug.h"

/* Semaphore table with VA-based mapping */
#define SEM_MAX 32
static struct semaphore sem_table[SEM_MAX];
static unsigned long sem_va[SEM_MAX];  /* user VA mapped to this slot */
static int sem_count = 0;

struct semaphore *sem_lookup(unsigned long user_va)
{
    int i;
    /* Search existing mappings */
    for (i = 0; i < sem_count; i++) {
        if (sem_va[i] == user_va)
            return &sem_table[i];
    }
    /* Allocate new slot */
    if (sem_count >= SEM_MAX) return &sem_table[0]; /* fallback */
    i = sem_count++;
    sem_va[i] = user_va;
    sem_init(&sem_table[i], *(volatile int *)user_va);
    return &sem_table[i];
}

static void sem_enqueue(struct semaphore *s, struct proc *p)
{
    p->tq_next = s->wait_head;
    s->wait_head = p;
}

static struct proc *sem_dequeue(struct semaphore *s)
{
    if (!s->wait_head) return NULL;
    struct proc *p = s->wait_head;
    s->wait_head = p->tq_next;
    p->tq_next = NULL;
    return p;
}

void sem_init(struct semaphore *s, int value)
{
    s->count     = value;
    s->wait_head = NULL;
}

void sem_P(struct semaphore *s, struct trap_frame *tf)
{
    s->count--;
    if (s->count < 0) {
        struct proc *cur = sched_current();
        if (cur && cur->pid != 0) {
            cur->state = PROC_BLOCKED;
            sem_enqueue(s, cur);
            sched_block(tf);
        }
    }
}

void sem_V(struct semaphore *s)
{
    s->count++;
    if (s->count <= 0) {
        struct proc *p = sem_dequeue(s);
        if (p && p->state == PROC_BLOCKED) {
            p->state = PROC_READY;
            sched_enqueue(p);
        }
    }
}

void sem_reset_all(void)
{
    sem_count = 0;
}
