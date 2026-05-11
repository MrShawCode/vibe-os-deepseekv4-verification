/*
 * MyVibeOS User Library Implementation
 *
 * All output goes through the SYS_WRITE ecall to the kernel,
 * which forwards it to the OpenSBI console.
 */

#include "userlib.h"
#include "syscall.h"

/* --- Raw system call stubs --- */

static long sys_write(const char *buf, unsigned long len)
{
    register long a0 asm("a0") = (long)buf;
    register long a1 asm("a1") = (long)len;
    register long a7 asm("a7") = SYS_WRITE;
    __asm__ volatile ("ecall" : "+r"(a0) : "r"(a1), "r"(a7) : "memory");
    return a0;
}

void console_puts(const char *s)
{
    unsigned long len = 0;
    while (s[len]) len++;
    if (len) sys_write(s, len);
}

int console_getchar(void)
{
    register long a0 asm("a0") = 0;
    register long a7 asm("a7") = 15;  /* SYS_GETCHAR */
    __asm__ volatile("ecall" : "+r"(a0) : "r"(a7) : "memory");
    return (int)a0;
}

void console_putchar(char c)
{
    sys_write(&c, 1);
}

void yield(void)
{
    register long a7 asm("a7") = SYS_YIELD;
    __asm__ volatile ("ecall" :: "r"(a7) : "memory");
}

void sleep(int seconds)
{
    register long a0 asm("a0") = seconds;
    register long a7 asm("a7") = SYS_SLEEP;
    __asm__ volatile ("ecall" :: "r"(a0), "r"(a7) : "memory");
}

int fork(void)
{
    register long a7 asm("a7") = SYS_FORK;
    register long a0 asm("a0");
    __asm__ volatile ("ecall" : "=r"(a0) : "r"(a7) : "memory");
    return (int)a0;
}

int waitpid(int pid)
{
    register long a0 asm("a0") = pid;
    register long a7 asm("a7") = SYS_WAITPID;
    __asm__ volatile ("ecall" : "+r"(a0) : "r"(a7) : "memory");
    return (int)a0;
}

/* Semaphores: we use simple volatile ints in shared memory.
 * The kernel semaphore operations work on kernel-side sem_t objects.
 * For user-space, we use syscalls that take semaphore IDs. */
void sem_init(volatile int *s, int value)
{
    *s = value;
}

void sem_P(volatile int *s)
{
    register long a0 asm("a0") = (long)s;
    register long a7 asm("a7") = SYS_SEM_P;
    __asm__ volatile ("ecall" :: "r"(a0), "r"(a7) : "memory");
}

void sem_V(volatile int *s)
{
    register long a0 asm("a0") = (long)s;
    register long a7 asm("a7") = SYS_SEM_V;
    __asm__ volatile ("ecall" :: "r"(a0), "r"(a7) : "memory");
}

void _exit(int status)
{
    register long a0 asm("a0") = (long)status;
    register long a7 asm("a7") = SYS_EXIT;

    __asm__ volatile ("ecall" :: "r"(a0), "r"(a7) : "memory");
    __builtin_unreachable();
}

/* --- Minimal printf --- */

static void putchar_via_write(char c)
{
    sys_write(&c, 1);
}

static void putstr(const char *s)
{
    while (*s) putchar_via_write(*s++);
}

static void putdec(unsigned long n, int sign)
{
    if (sign && (long)n < 0) {
        putchar_via_write('-');
        n = -(long)n;
    }
    if (n >= 10) putdec(n / 10, 0);
    putchar_via_write('0' + (char)(n % 10));
}

static void puthex(unsigned long n)
{
    int i;
    for (i = 60; i >= 0; i -= 4) {
        int d = (int)((n >> i) & 0xf);
        if (d >= 10)
            putchar_via_write('a' + d - 10);
        else
            putchar_via_write('0' + d);
    }
}

void printf(const char *fmt, ...)
{
    __builtin_va_list args;
    __builtin_va_start(args, fmt);

    while (*fmt) {
        if (*fmt != '%') {
            putchar_via_write(*fmt++);
            continue;
        }
        fmt++;
        switch (*fmt) {
        case '%':
            putchar_via_write('%');
            break;
        case 's':
            putstr(__builtin_va_arg(args, const char *));
            break;
        case 'd':
            putdec(__builtin_va_arg(args, int), 1);
            break;
        case 'x':
            puthex(__builtin_va_arg(args, unsigned int));
            break;
        case 'c':
            putchar_via_write((char)__builtin_va_arg(args, int));
            break;
        default:
            putchar_via_write('%');
            putchar_via_write(*fmt);
            break;
        }
        fmt++;
    }

    __builtin_va_end(args);
}
