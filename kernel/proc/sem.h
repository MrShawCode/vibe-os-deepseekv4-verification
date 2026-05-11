/*
 * MyVibeOS Counting Semaphore
 */

#ifndef _SEM_H
#define _SEM_H

struct proc;
struct trap_frame;

struct semaphore {
    int count;
    struct proc *wait_head;
};

void sem_init(struct semaphore *s, int value);

/* sem_P: decrement, block via sched_block(tf) if count < 0 */
void sem_P(struct semaphore *s, struct trap_frame *tf);

/* sem_V: increment, wake one waiter if any */
void sem_V(struct semaphore *s);

/* Reset all semaphores (call between application runs) */
void sem_reset_all(void);

#endif /* _SEM_H */
