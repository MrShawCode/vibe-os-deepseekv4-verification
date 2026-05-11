/*
 * MyVibeOS sleepdemo — Block/Wakeup & Timer Demo
 *
 * Loops 5 times: prints "hello world", then sleeps 5 seconds.
 */

#include "userlib.h"

void main(void)
{
    int i;
    for (i = 1; i <= 5; i++) {
        printf("hello world [%d/5]\n", i);
        if (i < 5)
            sleep(5);
    }
    printf("sleepdemo: done\n");
    _exit(0);
}
