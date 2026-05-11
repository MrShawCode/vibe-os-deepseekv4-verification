/*
 * MyVibeOS bigloop — Preemptive Scheduling Demo
 *
 * Runs a large multiply-add loop for ~5 seconds without calling yield.
 * Designed to be preempted by the 100ms round-robin timer.
 */

#include "userlib.h"

void main(void)
{
    volatile unsigned long x = 1;
    volatile int i;

    printf("bigloop: starting (200M iterations, no yield)\n");

    for (i = 0; i < 200000000; i++) {
        x = x * 1103515245 + 12345;
    }

    printf("bigloop: done (x=0x%x)\n", (unsigned int)x);
    _exit(0);
}
