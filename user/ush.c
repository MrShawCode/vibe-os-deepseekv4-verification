/*
 * MyVibeOS User Shell (ush)
 * Built-in: ls, cat, run, fsck, exit, help
 */
#include "userlib.h"
#ifndef NULL
#define NULL ((void*)0)
#endif

static int sys_readdir(char *buf, int sz) {
    register long a0 asm("a0")=(long)buf; register long a1 asm("a1")=sz;
    register long a7 asm("a7")=10;
    __asm__("ecall":"+r"(a0):"r"(a1),"r"(a7):"memory"); return (int)a0;
}
static int sys_readdir2(const char *p, char *b, int sz) {
    register long a0 asm("a0")=(long)p; register long a1 asm("a1")=(long)b;
    register long a2 asm("a2")=sz; register long a7 asm("a7")=16;
    __asm__("ecall":"+r"(a0):"r"(a1),"r"(a2),"r"(a7):"memory"); return (int)a0;
}
static int sys_open(const char *p) {
    register long a0 asm("a0")=(long)p; register long a7 asm("a7")=11;
    __asm__("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_read(int fd, char *b, int sz) {
    register long a0 asm("a0")=fd; register long a1 asm("a1")=(long)b;
    register long a2 asm("a2")=sz; register long a7 asm("a7")=12;
    __asm__("ecall":"+r"(a0):"r"(a1),"r"(a2),"r"(a7):"memory"); return (int)a0;
}
static int sys_exec(const char *p) {
    register long a0 asm("a0")=(long)p; register long a7 asm("a7")=13;
    __asm__("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_fsck(void) {
    register long a7 asm("a7")=14; register long a0 asm("a0");
    __asm__("ecall":"=r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_devplan(void) {
    register long a7 asm("a7")=18; register long a0 asm("a0");
    __asm__ volatile("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_netdev(void) {
    register long a7 asm("a7")=19; register long a0 asm("a0");
    __asm__ volatile("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_netinfo(void) {
    register long a7 asm("a7")=20; register long a0 asm("a0");
    __asm__ volatile("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_netstat(void) {
    register long a7 asm("a7")=21; register long a0 asm("a0");
    __asm__ volatile("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_nettest(void) {
    register long a7 asm("a7")=22; register long a0 asm("a0");
    __asm__ volatile("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_ipconfig(const char *ip, const char *mask) {
    register long a0 asm("a0")=(long)ip; register long a1 asm("a1")=(long)mask;
    register long a7 asm("a7")=23;
    __asm__ volatile("ecall":"+r"(a0):"r"(a1),"r"(a7):"memory"); return (int)a0;
}
static int sys_ping(const char *dst, int count) {
    register long a0 asm("a0")=(long)dst; register long a1 asm("a1")=count;
    register long a7 asm("a7")=24;
    __asm__ volatile("ecall":"+r"(a0):"r"(a1),"r"(a7):"memory"); return (int)a0;
}
static int sys_devdiag(void) {
    register long a7 asm("a7")=25; register long a0 asm("a0");
    __asm__ volatile("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}
static int sys_netfuture(void) {
    register long a7 asm("a7")=26; register long a0 asm("a0");
    __asm__ volatile("ecall":"+r"(a0):"r"(a7):"memory"); return (int)a0;
}

static void print_list(char *dbuf, int n) {
    if (n<0){printf("ls: error\n");return;}
    if (n==0){printf("(empty)\n");return;}
    int p=0; while(p<n){printf("  %s\n",dbuf+p); while(p<n&&dbuf[p])p++; p++;}
}

static int startswith(const char *s, const char *pre) {
    while (*pre) { if (*s != *pre) return 0; s++; pre++; }
    return 1;
}

static void lower(char *s) { for (;*s;s++) if (*s>='A'&&*s<='Z') *s+='a'-'A'; }

void main(void)
{
    char buf[64];
    printf("MyVibeOS User Shell\nType 'help' for commands.\n\n");

    for (;;) {
        printf("ush> ");
        int pos = 0;
        for (;;) {
            int c = console_getchar();
            if (c < 0) continue;
            if (c == '\r' || c == '\n') { console_putchar('\n'); break; }
            if ((c == '\b' || c == 0x7f) && pos > 0) { pos--; console_puts("\b \b"); }
            else if (pos < 62 && c >= ' ') { buf[pos++] = (char)c; console_putchar(c); }
        }
        buf[pos] = '\0';
        /* Lowercase only the command, not arguments */
        { int i = 0; while (buf[i] && buf[i] != ' ') { if (buf[i]>='A'&&buf[i]<='Z') buf[i]+='a'-'A'; i++; } }

        if (startswith(buf, "ls")) {
            char dbuf[256]; int n;
            const char *arg = buf[2] ? buf + 3 : NULL;
            n = arg ? sys_readdir2(arg, dbuf, 256) : sys_readdir(dbuf, 256);
            print_list(dbuf, n);
        } else if (startswith(buf, "cat ")) {
            const char *fn = buf + 4;
            int fd = sys_open(fn);
            if (fd < 0) { printf("cat: %s not found\n", fn); continue; }
            char rbuf[256]; int n = sys_read(fd, rbuf, 255);
            if (n < 0) { printf("cat: read error\n"); continue; }
            rbuf[n] = '\0'; printf("%s\n", rbuf);
        } else if (startswith(buf, "run ")) {
            const char *fn = buf + 4;
            int pid = fork();
            if (pid < 0) { printf("fork: failed\n"); continue; }
            if (pid == 0) {
                /* Child: exec the requested program */
                int rc = sys_exec(fn);
                if (rc < 0) { printf("exec: %s failed\n", fn); }
                _exit(rc < 0 ? -1 : 0);
            }
            /* Parent: wait for child to complete */
            printf("[%d] %s\n", pid, fn);
            waitpid(pid);
            printf("[%d] done\n", pid);
        } else if (startswith(buf, "fsck")) {
            sys_fsck();
        } else if (startswith(buf, "devplan")) {
            sys_devplan();
        } else if (startswith(buf, "netdev")) {
            sys_netdev();
        } else if (startswith(buf, "netinfo")) {
            sys_netinfo();
        } else if (startswith(buf, "netstat")) {
            sys_netstat();
        } else if (startswith(buf, "nettest")) {
            sys_nettest();
        } else if (startswith(buf, "ipconfig")) {
            /* ipconfig eth0 <ip> <mask> */
            char *args = buf + 8;
            while (*args == ' ') args++;  /* skip ifname */
            while (*args && *args != ' ') args++;
            while (*args == ' ') args++;
            char *ip = args;
            while (*args && *args != ' ') args++;
            if (*args) { *args = '\0'; args++; }
            while (*args == ' ') args++;
            char *mask = args;
            while (*args && *args != ' ') args++;
            if (*args) *args = '\0';
            if (ip[0] && mask[0]) sys_ipconfig(ip, mask);
            else printf("usage: ipconfig <ifname> <ip> <mask>\n");
        } else if (startswith(buf, "ping")) {
            /* ping <ip> <count> */
            char *args = buf + 4;
            while (*args == ' ') args++;
            char *ip = args;
            while (*args && *args != ' ') args++;
            int cnt = 4; /* default */
            if (*args) { *args = '\0'; args++; }
            while (*args == ' ') args++;
            if (*args >= '0' && *args <= '9') {
                cnt = 0;
                while (*args >= '0' && *args <= '9')
                    cnt = cnt * 10 + (*args++ - '0');
            }
            if (ip[0]) sys_ping(ip, cnt);
            else printf("usage: ping <ip> <count>\n");
        } else if (startswith(buf, "devdiag")) {
            sys_devdiag();
        } else if (startswith(buf, "netfuture")) {
            sys_netfuture();
        } else if (startswith(buf, "exit")) {
            printf("bye\n"); _exit(0);
        } else if (startswith(buf, "help")) {
            printf("Commands:\n  ls [dir] - list\n  cat <f>  - show\n");
            printf("  run <prog> - execute\n  fsck - check\n");
            printf("  devplan - show device mgmt plan\n");
            printf("  netdev netinfo netstat - network\n");
            printf("  exit - quit\n");
        } else if (buf[0]) {
            printf("? %s\n", buf);
        }
    }
}
