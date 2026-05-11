/*
 * MyVibeOS Minimal User-Mode Library
 *
 * Provides printf() and _exit() via U-mode ecalls.
 */

#ifndef _USERLIB_H
#define _USERLIB_H

/* Print a null-terminated string to the console (via SYS_WRITE).
 * Only supports basic %s, %d, %x, %c, %% format specifiers. */
void printf(const char *fmt, ...);

/* Raw console I/O */
void console_puts(const char *s);
int  console_getchar(void);
void console_putchar(char c);

/* Exit the user program with the given status code (via SYS_EXIT). */
__attribute__((noreturn)) void _exit(int status);

/* Yield the CPU to the scheduler (cooperative multitasking). */
void yield(void);

/* Sleep for the specified number of seconds. */
void sleep(int seconds);

/* Create a child process. Returns child PID to parent, 0 to child. */
int fork(void);

/* Wait for a child process to exit. Returns exit code, or -1 on error. */
int waitpid(int pid);

/* Semaphore operations. 's' is a pointer to a kernel semaphore. */
void sem_init(volatile int *s, int value);
void sem_P(volatile int *s);
void sem_V(volatile int *s);

#endif /* _USERLIB_H */
