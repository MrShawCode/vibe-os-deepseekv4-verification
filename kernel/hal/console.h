/*
 * MyVibeOS Console Interface
 *
 * All console I/O is routed exclusively through OpenSBI.
 * No direct UART/serial/MMIO access is permitted.
 */

#ifndef _CONSOLE_H
#define _CONSOLE_H

/* Initialize console subsystem */
void console_init(void);

/* Write a single character to the console (via SBI) */
void console_putchar(int c);

/* Read a single character from the console (via SBI) */
int  console_getchar(void);

/* Write a null-terminated string to the console */
void console_puts(const char *s);

#endif /* _CONSOLE_H */
