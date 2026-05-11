/*
 * MyVibeOS First User Program — Hello World
 *
 * Prints "hello world" via printf → SYS_WRITE ecall → kernel → OpenSBI.
 */

#include "userlib.h"

void main(void)
{
    printf("hello world\n");
    _exit(0);
}
