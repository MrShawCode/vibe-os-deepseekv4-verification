/*
 * MyVibeOS Process Table Implementation
 */

#include "proc.h"
#include "../log.h"
#include "../mm/heap.h"
#include "../debug.h"

static struct proc procs[MAX_PROCS];
static int next_pid = PID_MIN;

__attribute__((unused)) static const char *state_name(proc_state_t s)
{
    switch (s) {
    case PROC_UNUSED:  return "UNUSED";
    case PROC_EMBRYO:  return "EMBRYO";
    case PROC_READY:   return "READY";
    case PROC_RUNNING: return "RUNNING";
    case PROC_BLOCKED: return "BLOCKED";
    case PROC_ZOMBIE:  return "ZOMBIE";
    default:           return "?";
    }
}

void proc_init(void)
{
    int i;
    for (i = 0; i < MAX_PROCS; i++) {
        procs[i].pid   = 0;
        procs[i].state = PROC_UNUSED;
        procs[i].name[0] = '\0';
        procs[i].next  = NULL;
    }
    kprintf("  Process table initialized (%d slots)\n", MAX_PROCS);
}

struct proc *proc_alloc(void)
{
    int i, tries;
    for (i = 0; i < MAX_PROCS; i++) {
        if (procs[i].state == PROC_UNUSED) {
            /* Find an unused PID */
            for (tries = 0; tries < PID_MAX; tries++) {
                int pid = next_pid++;
                if (next_pid > PID_MAX) next_pid = PID_MIN;
                if (!proc_find(pid)) {
                    procs[i].pid     = pid;
                    procs[i].state   = PROC_EMBRYO;
                    procs[i].next    = NULL;
                    procs[i].is_init = 0;
                    return &procs[i];
                }
            }
            return (struct proc *)0;
        }
    }
    return (struct proc *)0;
}

void proc_free(struct proc *p)
{
    if (p && p >= procs && p < &procs[MAX_PROCS]) {
        p->state = PROC_UNUSED;
        p->pid   = 0;
    }
}

struct proc *proc_find(int pid)
{
    int i;
    for (i = 0; i < MAX_PROCS; i++) {
        if (procs[i].pid == pid && procs[i].state != PROC_UNUSED) {
            return &procs[i];
        }
    }
    return (struct proc *)0;
}

void proc_model_dump(void)
{
    kprintf("\n");
    kprintf("=== Process Model Design ===\n");
    kprintf("\n");
    kprintf("[1] PCB (Process Control Block)\n");
    kprintf("    pid          : int (unique, %d-%d, PID 0 = idle)\n",
            PID_MIN, PID_MAX);
    kprintf("    state        : UNUSED/EMBRYO/READY/RUNNING/BLOCKED/ZOMBIE\n");
    kprintf("    name         : char[%d] (human-readable)\n", PROC_NAME_MAX);
    kprintf("    saved_tf     : full trap_frame snapshot\n");
    kprintf("    entry        : user entry point\n");
    kprintf("\n");

    kprintf("[2] Process States\n");
    kprintf("    UNUSED  (0) — slot is free\n");
    kprintf("    EMBRYO  (1) — being created (not yet schedulable)\n");
    kprintf("    READY   (2) — ready to run\n");
    kprintf("    RUNNING (3) — currently executing on a CPU\n");
    kprintf("    BLOCKED (4) — waiting for an event\n");
    kprintf("    ZOMBIE  (5) — terminated, awaiting reaping\n");
    kprintf("\n");

    kprintf("[3] PID Allocation\n");
    kprintf("    PID 0      : reserved for idle\n");
    kprintf("    Range      : %d - %d\n", PID_MIN, PID_MAX);
    kprintf("    Max slots  : %d\n", MAX_PROCS);
    kprintf("\n");

    kprintf("[4] Scheduler\n");
    kprintf("    Type       : round-robin, cooperative\n");
    kprintf("    Yield      : user calls yield() → SYS_YIELD → reschedule\n");
    kprintf("    Timer      : used to wake from idle (not for preemption)\n");
    kprintf("\n");

    kprintf("[5] Current Execution Entities\n");
    kprintf("    idle       (pid=0) — kernel idle loop (wfi)\n");
    kprintf("    yielddemo  (pid=1) — user program loaded via loadtest\n");
    kprintf("    kernel shell — runs as boot context, not a formal process\n");
    kprintf("\n");
    kprintf("================================\n");
    kprintf("\n");
}
