/*
 * MyVibeOS Kernel Logging System
 *
 * Provides a ring buffer for kernel messages, accessible via dmesg.
 */

#ifndef _LOG_H
#define _LOG_H

/* Initialize the log buffer */
void log_init(void);

/* Append a formatted message to the log buffer and console */
void kprintf(const char *fmt, ...);

/* Dump the entire log buffer to console */
void log_dump(void);

#endif /* _LOG_H */
