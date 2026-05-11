/*
 * MyVibeOS yielddemo — Cooperative Multitasking Demo
 *
 * Loops 5 times: prints a message, then yields the CPU.
 * After the 4th yield, performs the final (5th) iteration
 * and exits.
 */

#include "userlib.h"

void main(void)
{
    int i;
    for (i = 1; i <= 5; i++) {
        printf("yielddemo: loop %d/5\n", i);
        if (i < 5)
            yield();
    }
    printf("yielddemo: done\n");
    _exit(0);
}
