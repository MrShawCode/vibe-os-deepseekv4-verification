/*
 * MyVibeOS Debug Framework
 *
 * Provides:
 *   - Standard error codes with human-readable descriptions
 *   - Kernel panic and assertion macros
 *   - Register dump utilities
 *
 * All output goes through the existing log/console path (OpenSBI console).
 */

#ifndef _DEBUG_H
#define _DEBUG_H

#include "log.h"

#ifndef NULL
#define NULL ((void *)0)
#endif

struct trap_frame;

/* --- Error Codes --- */
#define E_OK       0
#define E_INVAL   (-1)
#define E_NOMEM   (-2)
#define E_BUSY    (-3)
#define E_NOTSUP  (-4)
#define E_FAULT   (-5)
#define E_AGAIN   (-6)
#define E_IO      (-7)
#define E_EXIST   (-8)
#define E_NODEV   (-9)

/* Return a human-readable description for an error code */
const char *strerror(int err);

/* --- Register Dump --- */

/* Read and print current CSR values */
void debug_dump_regs(void);

/* --- Kernel Panic --- */

/* Panic (normal context) — prints message, dumps regs, halts */
__attribute__((noreturn)) void panic(const char *msg);

/* Panic from trap handler — additionally prints trap frame info */
__attribute__((noreturn)) void panic_tf(struct trap_frame *tf, const char *msg);

/* --- Assertion --- */

#define assert(cond)                                                    \
    do {                                                                \
        if (!(cond)) {                                                  \
            kprintf("ASSERT FAILED: %s\n  at %s:%d\n",                 \
                    #cond, __FILE__, __LINE__);                         \
            panic("assertion failed");                                  \
        }                                                               \
    } while (0)

#endif /* _DEBUG_H */
