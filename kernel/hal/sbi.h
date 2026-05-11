/*
 * MyVibeOS SBI (Supervisor Binary Interface) Interface
 *
 * All console and system operations must go through OpenSBI ecalls.
 * Direct UART/MMIO access is strictly forbidden.
 */

#ifndef _SBI_H
#define _SBI_H

/* SBI return value */
struct sbiret {
    long error;
    long value;
};

/* SBI ecall: a7=EID, a6=FID, a0-a2=args */
struct sbiret sbi_ecall(long eid, long fid,
                         long arg0, long arg1, long arg2);

/* Legacy SBI extension IDs */
#define SBI_CONSOLE_PUTCHAR  0x01
#define SBI_CONSOLE_GETCHAR  0x02
#define SBI_SHUTDOWN         0x08

/* SBI TIME extension */
#define SBI_EXT_TIME         0x54494D45
#define SBI_SET_TIMER_FID    0

/* Set next timer event (stime_value in time CSR units) */
void sbi_set_timer(unsigned long stime_value);

/* SBI SRST (System Reset) extension */
#define SBI_EXT_SRST         0x53525354
#define SBI_SRST_SHUTDOWN    0x00

/* Shutdown types */
#define SBI_SHUTDOWN_TYPE     0   /* Shutdown */
#define SBI_REBOOT_TYPE       1   /* Cold reboot */

/* Convenience wrappers */
static inline void sbi_console_putchar(int c)
{
    sbi_ecall(SBI_CONSOLE_PUTCHAR, 0, c, 0, 0);
}

static inline int sbi_console_getchar(void)
{
    struct sbiret ret = sbi_ecall(SBI_CONSOLE_GETCHAR, 0, 0, 0, 0);
    return (int)ret.error;
}

static inline void sbi_shutdown(void)
{
    sbi_ecall(SBI_SHUTDOWN, 0, SBI_SHUTDOWN_TYPE, 0, 0);
}

#endif /* _SBI_H */
