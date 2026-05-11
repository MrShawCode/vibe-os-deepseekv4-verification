/*
 * MyVibeOS SBI ecall Implementation
 */

#include "sbi.h"

struct sbiret sbi_ecall(long eid, long fid,
                         long arg0, long arg1, long arg2)
{
    struct sbiret ret;

    register long a0 asm("a0") = arg0;
    register long a1 asm("a1") = arg1;
    register long a2 asm("a2") = arg2;
    register long a6 asm("a6") = fid;
    register long a7 asm("a7") = eid;

    __asm__ volatile (
        "ecall"
        : "+r"(a0), "+r"(a1)
        : "r"(a2), "r"(a6), "r"(a7)
        : "memory"
    );

    ret.error = a0;
    ret.value = a1;
    return ret;
}

/*
 * SBI TIME: sbi_set_timer
 *
 * Programs the next timer interrupt.
 * When the time CSR reaches stime_value, a Supervisor Timer
 * Interrupt is raised.
 */
void sbi_set_timer(unsigned long stime_value)
{
    register unsigned long a0 asm("a0") = stime_value;
    register long a6 asm("a6") = SBI_SET_TIMER_FID;
    register long a7 asm("a7") = SBI_EXT_TIME;

    __asm__ volatile (
        "ecall"
        : "+r"(a0)
        : "r"(a6), "r"(a7)
        : "a1", "memory"
    );
}
