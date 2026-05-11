/*
 * MyVibeOS Scheduler
 *
 * Minimal round-robin cooperative scheduler with an idle process.
 */

#ifndef _SCHED_H
#define _SCHED_H

#include "proc.h"

/* Initialise the scheduler and idle process */
void sched_init(void);

/*
 * Yield the current process.  Called from the SYS_YIELD handler.
 * Saves the current context (from tf) and switches to the next
 * ready process, or to idle if none is ready.
 */
void sched_yield(struct trap_frame *tf);

/*
 * Block the current process (save context, switch away without
 * re-enqueueing).  Used for sleep / wait / etc.
 */
void sched_block(struct trap_frame *tf);

/*
 * Called from the timer interrupt handler.  If the current process
 * is idle and a user process is ready, schedules it.
 */
void sched_tick(void);

/* Print process list (for 'ps' shell command) */
void sched_ps(void);

/* Retrieve / set the current running process */
struct proc *sched_current(void);
void        sched_set_current(struct proc *p);

/* Add a process to the ready queue */
void sched_enqueue(struct proc *p);

/* Remove a process from the ready queue */
void sched_remove(struct proc *p);

/* Reset current to idle (called when process exits) */
void sched_reset_to_idle(void);

/* Show scheduler statistics (for 'schedinfo' command) */
void sched_info(void);

#endif /* _SCHED_H */
