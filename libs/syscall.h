/*
 * MyVibeOS User-Mode System Call Numbers
 */

#ifndef _SYSCALL_H
#define _SYSCALL_H

#define SYS_EXIT    1
#define SYS_WRITE   2
#define SYS_YIELD   3
#define SYS_SLEEP   4
#define SYS_FORK    5
#define SYS_SEM_P   6
#define SYS_SEM_V   7
#define SYS_READDIR 10
#define SYS_OPEN    11
#define SYS_READ    12
#define SYS_EXEC    13
#define SYS_FSCK   14
#define SYS_GETCHAR   15
#define SYS_READDIR2  16
#define SYS_WAITPID   17
#define SYS_DEVPLAN   18
#define SYS_NETDEV    19
#define SYS_NETINFO   20
#define SYS_NETSTAT   21
#define SYS_NETTEST   22
#define SYS_IPCONFIG  23
#define SYS_PING      24
#define SYS_DEVDIAG   25
#define SYS_NETFUTURE 26

#endif /* _SYSCALL_H */
