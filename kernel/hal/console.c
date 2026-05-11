/*
 * MyVibeOS Console Implementation
 *
 * All output goes through OpenSBI sbi_console_putchar.
 * All input comes through OpenSBI sbi_console_getchar.
 */

#include "console.h"
#include "sbi.h"

void console_init(void)
{
    /* No hardware init needed; OpenSBI handles the UART. */
}

void console_putchar(int c)
{
    sbi_console_putchar(c);
}

int console_getchar(void)
{
    return sbi_console_getchar();
}

void console_puts(const char *s)
{
    while (*s) {
        console_putchar(*s++);
    }
}
