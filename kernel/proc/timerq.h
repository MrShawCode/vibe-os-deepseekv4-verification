/*
 * MyVibeOS Timer Queue
 *
 * Manages a sorted list of blocked processes waiting for a specific
 * wakeup tick.  On each timer interrupt, expired entries are woken.
 */

#ifndef _TIMERQ_H
#define _TIMERQ_H

struct proc;

/* Add a process to the timer queue, sorted by its wakeup_tick field. */
void timerq_add(struct proc *p);

/* Remove a process from the timer queue (e.g. on early wakeup). */
void timerq_remove(struct proc *p);

/*
 * Called from the timer interrupt handler.
 * Wakes all processes whose wakeup_tick <= current_tick.
 */
void timerq_check(int current_tick);

/* Print the timer queue (for 'timerqueue' shell command). */
void timerq_dump(int current_tick);

#endif /* _TIMERQ_H */
