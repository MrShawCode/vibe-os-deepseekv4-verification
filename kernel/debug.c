/*
 * MyVibeOS Debug Utilities
 *
 * Panic, register dump, and error code translation.
 * All output goes through kprintf -> OpenSBI console.
 */

#include "debug.h"
#include "hal/sbi.h"
#include "trap/trap.h"

/* --- Error Code Translation --- */

const char *strerror(int err)
{
    switch (err) {
    case E_OK:     return "OK";
    case E_INVAL:  return "Invalid argument";
    case E_NOMEM:  return "No memory available";
    case E_BUSY:   return "Resource busy";
    case E_NOTSUP: return "Operation not supported";
    case E_FAULT:  return "Bad address / access fault";
    case E_AGAIN:  return "Try again / would block";
    case E_IO:     return "I/O error";
    case E_EXIST:  return "Resource already exists";
    case E_NODEV:  return "No such device";
    default:       return "Unknown error code";
    }
}

/* --- Register Dump --- */

void debug_dump_regs(void)
{
    unsigned long sepc, sstatus, scause, stval;
    unsigned long stvec, sscratch, sie, sip, satp;

    __asm__ volatile ("csrr %0, sepc"     : "=r"(sepc));
    __asm__ volatile ("csrr %0, sstatus"  : "=r"(sstatus));
    __asm__ volatile ("csrr %0, scause"   : "=r"(scause));
    __asm__ volatile ("csrr %0, stval"    : "=r"(stval));
    __asm__ volatile ("csrr %0, stvec"    : "=r"(stvec));
    __asm__ volatile ("csrr %0, sscratch" : "=r"(sscratch));
    __asm__ volatile ("csrr %0, sie"      : "=r"(sie));
    __asm__ volatile ("csrr %0, sip"      : "=r"(sip));
    __asm__ volatile ("csrr %0, satp"     : "=r"(satp));

    kprintf("\n--- Register Dump ---\n");
    kprintf("sepc     = 0x%lx\n", sepc);
    kprintf("sstatus  = 0x%lx\n", sstatus);
    kprintf("scause   = 0x%lx\n", scause);
    kprintf("stval    = 0x%lx\n", stval);
    kprintf("stvec    = 0x%lx\n", stvec);
    kprintf("sscratch = 0x%lx\n", sscratch);
    kprintf("sie      = 0x%lx\n", sie);
    kprintf("sip      = 0x%lx\n", sip);
    kprintf("satp     = 0x%lx\n", satp);
    kprintf("-----------------------\n\n");
}

/* --- Kernel Panic --- */

void panic(const char *msg)
{
    kprintf("\n!!! KERNEL PANIC !!!\n");
    kprintf("%s\n\n", msg);
    debug_dump_regs();
    kprintf("System halted.\n");
    sbi_shutdown();
    __builtin_unreachable();
}

void panic_tf(struct trap_frame *tf, const char *msg)
{
    kprintf("\n!!! KERNEL PANIC !!!\n");
    kprintf("%s\n\n", msg);
    kprintf("--- Trap Frame ---\n");
    kprintf("sepc    = 0x%lx\n", tf->sepc);
    kprintf("sstatus = 0x%lx\n", tf->sstatus);
    kprintf("scause  = 0x%lx (%ld)\n", tf->scause, tf->scause);
    kprintf("stval   = 0x%lx\n", tf->stval);
    kprintf("------------------\n\n");
    debug_dump_regs();
    kprintf("System halted.\n");
    sbi_shutdown();
    __builtin_unreachable();
}
