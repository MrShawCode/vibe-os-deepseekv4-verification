/*
 * pingdemo — Minimal ICMP echo user program
 *
 * Calls the kernel ping service to send ICMP echo requests
 * and receive replies.  Demonstrates user-kernel network path.
 */
#include "../libs/userlib.h"
#include "../libs/syscall.h"

static int sys_ipconfig(const char *ip, const char *mask)
{
    register long a0 asm("a0") = (long)ip;
    register long a1 asm("a1") = (long)mask;
    register long a7 asm("a7") = SYS_IPCONFIG;
    __asm__ volatile("ecall":"+r"(a0):"r"(a1),"r"(a7):"memory");
    return (int)a0;
}

static int sys_ping(const char *dst, int count)
{
    register long a0 asm("a0") = (long)dst;
    register long a1 asm("a1") = count;
    register long a7 asm("a7") = SYS_PING;
    __asm__ volatile("ecall":"+r"(a0):"r"(a1),"r"(a7):"memory");
    return (int)a0;
}

void main(void)
{
    printf("pingdemo: ICMP Echo Test\n");

    /* Configure interface */
    printf("pingdemo: configuring eth0 10.0.2.15/255.255.255.0\n");
    sys_ipconfig("10.0.2.15", "255.255.255.0");

    /* Ping gateway */
    printf("pingdemo: pinging 10.0.2.2 count=3\n");
    int rc = sys_ping("10.0.2.2", 3);
    printf("pingdemo: result = %d\n", rc);

    _exit(0);
}
