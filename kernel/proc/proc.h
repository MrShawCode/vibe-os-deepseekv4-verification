/*
 * MyVibeOS Process Model
 *
 * Single-address-space teaching OS with cooperative scheduling.
 */

#ifndef _PROC_H
#define _PROC_H

#include "../trap/trap.h"

/* --- Constants --- */

#define MAX_PROCS       64
#define PROC_NAME_MAX   32

#define PID_IDLE        0
#define PID_MIN         1
#define PID_MAX         32767

/* --- Process State --- */

typedef enum {
    PROC_UNUSED  = 0,
    PROC_EMBRYO  = 1,
    PROC_READY   = 2,
    PROC_RUNNING = 3,
    PROC_BLOCKED = 4,
    PROC_ZOMBIE  = 5,
} proc_state_t;

/* --- Process Control Block --- */

struct proc {
    int           pid;
    proc_state_t  state;
    char          name[PROC_NAME_MAX];

    /* Full user-mode trap frame saved at last context switch */
    struct trap_frame saved_tf;

    /* Entry point (set at creation, used for first run) */
    unsigned long entry;

    /* Scheduling linked list */
    struct proc  *next;

    /* Timer queue: ticks at which this process should be woken */
    int           wakeup_tick;

    /* Timer queue linked list */
    struct proc  *tq_next;

    /* Flags: is this the initial process (started by loader)? */
    int           is_init;

    /* Fork/exec/wait support */
    struct proc  *parent;         /* parent process (NULL for init) */
    int           waiting;        /* pid this process is waiting for, or 0 */
    int           exit_code;      /* exit code for waitpid */
};

/* --- Public API --- */

void proc_init(void);
void proc_model_dump(void);

/* Allocate a new process slot.  Returns NULL if table is full. */
struct proc *proc_alloc(void);

/* Free a process slot back to the unused pool. */
void proc_free(struct proc *p);

/* Look up a process by PID. */
struct proc *proc_find(int pid);

#endif /* _PROC_H */
