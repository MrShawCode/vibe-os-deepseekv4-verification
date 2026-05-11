/*
 * MyVibeOS Kernel Logging Implementation
 *
 * Uses a static ring buffer. kprintf currently supports a minimal
 * subset of format specifiers (%s, %d, %lx, %c, %%) sufficient
 * for boot and shell output.
 */

#include "log.h"
#include "hal/console.h"

/* Ring buffer for dmesg */
#define LOG_BUF_SIZE 8192
static char log_buf[LOG_BUF_SIZE];
static int  log_wpos;         /* Write position */
static int  log_count;        /* Total bytes written (for wrap detection) */

void log_init(void)
{
    log_wpos = 0;
    log_count = 0;
}

/* Write one character to both console and log buffer */
static void log_putc(int c)
{
    console_putchar(c);
    if (log_wpos < LOG_BUF_SIZE) {
        log_buf[log_wpos++] = (char)c;
    } else {
        /* Buffer full: wrap around */
        log_wpos = 0;
    }
    log_count++;
}

/* Minimal printf engine */
void kprintf(const char *fmt, ...)
{
    __builtin_va_list va;
    __builtin_va_start(va, fmt);

    while (*fmt) {
        if (*fmt != '%') {
            log_putc(*fmt++);
            continue;
        }
        fmt++; /* Skip '%' */

        switch (*fmt) {
        case '%':
            log_putc('%');
            break;
        case 'c':
            log_putc(__builtin_va_arg(va, int));
            break;
        case 's': {
            const char *s = __builtin_va_arg(va, const char *);
            if (!s) s = "(null)";
            while (*s) log_putc(*s++);
            break;
        }
        case 'd': {
            long d = __builtin_va_arg(va, long);
            if (d < 0) {
                log_putc('-');
                d = -d;
            }
            if (d == 0) {
                log_putc('0');
            } else {
                char tmp[32];
                int i = 0;
                while (d > 0) {
                    tmp[i++] = '0' + (d % 10);
                    d /= 10;
                }
                while (i--) log_putc(tmp[i]);
            }
            break;
        }
        case 'l':
            fmt++;
            if (*fmt == 'x') {
                unsigned long x = __builtin_va_arg(va, unsigned long);
                if (x == 0) {
                    log_putc('0');
                } else {
                    char tmp[32];
                    int i = 0;
                    while (x > 0) {
                        int d = x & 0xf;
                        tmp[i++] = d < 10 ? '0' + d : 'a' + d - 10;
                        x >>= 4;
                    }
                    while (i--) log_putc(tmp[i]);
                }
            } else if (*fmt == 'd') {
                long d = __builtin_va_arg(va, long);
                if (d < 0) {
                    log_putc('-');
                    d = -d;
                }
                if (d == 0) {
                    log_putc('0');
                } else {
                    char tmp[32];
                    int i = 0;
                    while (d > 0) {
                        tmp[i++] = '0' + (d % 10);
                        d /= 10;
                    }
                    while (i--) log_putc(tmp[i]);
                }
            } else if (*fmt == 'u') {
                unsigned long u = __builtin_va_arg(va, unsigned long);
                if (u == 0) {
                    log_putc('0');
                } else {
                    char tmp[32];
                    int i = 0;
                    while (u > 0) {
                        tmp[i++] = '0' + (u % 10);
                        u /= 10;
                    }
                    while (i--) log_putc(tmp[i]);
                }
            }
            break;
        default:
            log_putc('%');
            log_putc(*fmt);
            break;
        }
        fmt++;
    }

    __builtin_va_end(va);
}

void log_dump(void)
{
    console_puts("\n--- Boot Log (dmesg) ---\n");

    if (log_count == 0) {
        console_puts("(no messages)\n");
        console_puts("--- End of Log ---\n");
        return;
    }

    /* Determine start position in the ring buffer */
    int start;
    int len;
    if (log_count <= LOG_BUF_SIZE) {
        /* Buffer hasn't wrapped */
        start = 0;
        len = log_wpos;
    } else {
        /* Buffer has wrapped */
        start = log_wpos;
        len = LOG_BUF_SIZE;
    }

    for (int i = 0; i < len; i++) {
        int idx = (start + i) % LOG_BUF_SIZE;
        console_putchar(log_buf[idx]);
    }

    if (log_buf[(start + len - 1) % LOG_BUF_SIZE] != '\n')
        console_putchar('\n');

    console_puts("--- End of Log ---\n");
}
