/*
 * MyVibeOS pcdemo — Producer-Consumer with fork & semaphore
 */

#include "userlib.h"

#define MUTEX  0
#define EMPTY  1
#define FULL   2

volatile int sems[3];
volatile int buffer;
volatile int produced;
volatile int consumed;

void producer(void)
{
    int i;
    for (i = 0; i < 25; i++) {
        sem_P(&sems[EMPTY]);
        sem_P(&sems[MUTEX]);
        buffer = 42;
        produced++;
        sem_V(&sems[MUTEX]);
        sem_V(&sems[FULL]);
    }
    _exit(0);
}

void consumer(void)
{
    for (;;) {
        sem_P(&sems[FULL]);
        sem_P(&sems[MUTEX]);
        if (consumed >= 50) {
            sem_V(&sems[MUTEX]);
            sem_V(&sems[FULL]);
            break;
        }
        buffer = 0;
        consumed++;
        sem_V(&sems[MUTEX]);
        sem_V(&sems[EMPTY]);
    }
    _exit(0);
}

void main(void)
{
    int i, pid;

    sem_init(&sems[MUTEX], 1);
    sem_init(&sems[EMPTY], 1);
    sem_init(&sems[FULL],  0);
    produced = 0;
    consumed = 0;

    printf("pcdemo: 2P+2C, 50 items\n");

    for (i = 0; i < 2; i++) {
        pid = fork();
        if (pid == 0) { producer(); return; }
    }
    for (i = 0; i < 2; i++) {
        pid = fork();
        if (pid == 0) { consumer(); return; }
    }

    for (i = 0; i < 5; i++) sleep(1);

    printf("\npcdemo: produced=%d consumed=%d\n", produced, consumed);
    _exit(0);
}
