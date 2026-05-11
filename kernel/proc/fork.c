/*
 * MyVibeOS fork()
 *
 * Creates a child that shares the parent's identity-mapped address
 * space but gets its own PCB, saved context, and user stack.
 */

#include "proc.h"
#include "sched.h"
#include "timerq.h"
#include "../trap/trap.h"
#include "../mm/vm.h"
#include "../mm/page.h"
#include "../log.h"

#define ALIGN_DN(addr, align)  ((addr) & ~((unsigned long)(align) - 1))

int do_fork(struct trap_frame *tf)
{
    struct proc *child;
    unsigned long child_stack_base, child_sp, parent_stack_base;
    int child_pid;
    void *pa;

    child = proc_alloc();
    if (!child) return -1;

    child_pid = child->pid;
    child->name[0] = 'p'; child->name[1] = 'c';
    child->name[2] = '0' + (child_pid % 10);
    child->name[3] = 0;

    /* Track parent for wait */
    extern struct proc *sched_current(void);
    child->parent = sched_current();
    child->waiting = 0;
    child->exit_code = 0;

    /* Copy parent context */
    child->saved_tf = *tf;

    /* Allocate child's own user stack page.
     * Use 0x30000+ to avoid overlapping with child program
     * addresses (0x20000 for child.ld). */
    child_stack_base = 0x30000UL + (unsigned long)child_pid * PAGE_SIZE;
    child_sp = child_stack_base + PAGE_SIZE;
    pa = alloc_page();
    if (!pa) { proc_free(child); return -1; }
    vm_map_page(child_stack_base, (unsigned long)pa, PTE_RW | PTE_U);

    /* Copy parent stack page to child */
    parent_stack_base = ALIGN_DN(tf->sp, (unsigned long)PAGE_SIZE);
    {
        unsigned char *src = (unsigned char *)parent_stack_base;
        unsigned char *dst = (unsigned char *)child_stack_base;
        unsigned long i;
        for (i = 0; i < PAGE_SIZE; i++) dst[i] = src[i];
    }

    /* Adjust child sp to its own stack */
    child->saved_tf.sp = child_sp - (parent_stack_base + PAGE_SIZE - tf->sp);

    /* Return values */
    tf->a0 = child_pid;
    child->saved_tf.a0 = 0;

    /* Both skip ecall */
    tf->sepc += 4;
    child->saved_tf.sepc = tf->sepc;

    child->state = PROC_READY;
    sched_enqueue(child);

    return child_pid;
}
