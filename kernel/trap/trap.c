/*
 * MyVibeOS Trap Dispatcher
 *
 * Receives a trap_frame from entry.S and dispatches based on scause.
 *
 * Synchronous exceptions  → trap_dispatch_sync()
 * Interrupts (bit 63 set)  → trap_dispatch_irq()
 *   - IRQ 5: Supervisor Timer    → clock_handler (via irq_dispatch)
 *   - IRQ 9: External (PLIC)     → claim → irq_dispatch → complete
 */

#include "trap.h"
#include "../hal/console.h"
#include "../log.h"
#include "../hal/sbi.h"
#include "../irq.h"
#include "../debug.h"
#include "../proc/loader.h"
#include "../proc/sched.h"
#include "../proc/timerq.h"
#include "../proc/sem.h"
#include "../clock.h"
#include "../fs/fat32.h"
#include "../dev/device.h"
#include "../dev/netdev.h"
#include "../net/net.h"
#include "../mm/page.h"

/* System call numbers (shared with libs/syscall.h) */
#define SYS_EXIT     1
#define SYS_WRITE    2
#define SYS_YIELD    3
#define SYS_SLEEP    4
#define SYS_FORK     5
#define SYS_SEM_P    6
#define SYS_SEM_V    7
#define SYS_READDIR  10
#define SYS_OPEN     11
#define SYS_READ     12
#define SYS_EXEC     13
#define SYS_FSCK     14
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

/* Forward declaration for fork */
int do_fork(struct trap_frame *tf);

/* Per-hart trap frame area (single hart for now).
 * Exported for use by switch.S via loader.c */
struct trap_frame tf_area;

/*
 * Global pointers used by the sscratch-free trap entry (entry.S).
 *   trap_frame_ptr  — address of tf_area
 *   trap_saved_sp   — temporary storage for original sp on trap entry
 *   trap_kernel_sp  — safe kernel stack pointer for U-mode traps
 */
unsigned long trap_frame_ptr;
unsigned long trap_saved_sp;
unsigned long trap_kernel_sp;

/* Forward declarations */
static void trap_dispatch_sync(struct trap_frame *tf);
static void trap_dispatch_irq(struct trap_frame *tf);
static void handle_uecall(struct trap_frame *tf);
static void trap_print_info(const char *type, struct trap_frame *tf);

/* --- Public API --- */

void trap_init(void)
{
    /* Set up the sscratch-free globals used by entry.S */
    trap_frame_ptr = (unsigned long)&tf_area;

    /*
     * Use the linker-defined stack top as the emergency kernel sp
     * for U-mode traps and idle context.  Using the current sp would
     * point into the middle of the boot stack and cause idle's timer
     * handler to corrupt active stack frames.
     */
    extern unsigned long _stack_top;
    trap_kernel_sp = (unsigned long)&_stack_top;

    /* Set stvec to direct mode pointing to _trap_entry */
    extern unsigned long _trap_entry;
    unsigned long vec = (unsigned long)&_trap_entry;
    __asm__ volatile ("csrw stvec, %0" :: "r"(vec));

    kprintf("  Trap vector installed: stvec = 0x%lx\n", vec);
    kprintf("  Trap frame @ 0x%lx (size %d bytes)\n",
            (unsigned long)&tf_area, (int)sizeof(tf_area));
    kprintf("  Kernel emergency sp = 0x%lx\n", trap_kernel_sp);

    /* Enable SUM globally — monolithic kernel always accesses user memory */
    {
        unsigned long s;
        __asm__ volatile("csrr %0, sstatus" : "=r"(s));
        s |= (1UL << 18);  /* SUM bit */
        __asm__ volatile("csrw sstatus, %0" :: "r"(s));
        __asm__ volatile("csrr %0, sstatus" : "=r"(s));
        kprintf("  SUM enabled (sstatus=0x%lx)\n", s);
    }
}

void trap_handler(struct trap_frame *tf)
{
    if (tf->scause & (1UL << 63)) {
        trap_dispatch_irq(tf);
    } else {
        trap_dispatch_sync(tf);
    }
}

/* --- Synchronous Exception Dispatch --- */

static void trap_dispatch_sync(struct trap_frame *tf)
{
    unsigned long cause = tf->scause & 0x7FFFFFFFFFFFFFFFUL;

    switch (cause) {
    case 0:  /* Instruction address misaligned */
        trap_print_info("Instruction Address Misaligned", tf);
        panic_tf(tf, "Instruction address misaligned");

    case 2:  /* Illegal instruction */
        trap_print_info("Illegal Instruction", tf);
        panic_tf(tf, "Illegal instruction");

    case 3:  /* Breakpoint — used by exptest */
        tf->sepc += 4;
        return;

    case 5:  /* Load access fault */
        trap_print_info("Load Access Fault", tf);
        panic_tf(tf, "Load access fault");

    case 7:  /* Store/AMO access fault */
        trap_print_info("Store/AMO Access Fault", tf);
        panic_tf(tf, "Store/AMO access fault");

    case 8:  /* Environment call from U-mode */
        handle_uecall(tf);
        return;

    case 9:  /* Environment call from S-mode (should not arrive here;
              * SBI ecalls are handled by M-mode) */
        trap_print_info("S-mode Ecall", tf);
        panic_tf(tf, "Unexpected S-mode ecall in S-mode trap");

    case 12: /* Instruction page fault */
        trap_print_info("Instruction Page Fault", tf);
        panic_tf(tf, "Instruction page fault");

    case 13: /* Load page fault */
        trap_print_info("Load Page Fault", tf);
        panic_tf(tf, "Load page fault");

    case 15: /* Store/AMO page fault */
        trap_print_info("Store/AMO Page Fault", tf);
        panic_tf(tf, "Store/AMO page fault");

    default:
        kprintf("\n[TRAP] Unknown sync exception: scause = %ld (0x%lx)\n",
                cause, cause);
        panic_tf(tf, "Unknown synchronous exception");
    }
}

/* --- Interrupt Dispatch --- */

static void trap_dispatch_irq(struct trap_frame *tf)
{
    unsigned long cause = tf->scause & 0x7FFFFFFFFFFFFFFFUL;

    switch (cause) {
    case 5:  /* Supervisor timer interrupt */
        irq_dispatch(IRQ_TIMER);
        timerq_check((int)clock_get_ticks());
        sched_tick();
        break;

    case 9: {  /* Supervisor external interrupt (PLIC) */
        int irq = irq_claim();
        if (irq > 0) {
            irq_dispatch(irq);
            irq_complete(irq);
        }
        break;
    }

    default:
        kprintf("[IRQ] Unknown interrupt: scause = %ld (0x%lx)\n",
                cause, cause);
        break;
    }
}

/* --- U-mode Ecall Handler --- */

static void handle_uecall(struct trap_frame *tf)
{
    long sysno = tf->a7;

    /*
     * Enable SUM so the kernel can access user memory.
     * Must set BOTH the CSR (for immediate use during handler)
     * AND the trap frame (so entry.S restores it on sret).
     */
    {
        unsigned long s;
        __asm__ volatile("csrr %0, sstatus" : "=r"(s));
        s |= (1UL << 18);
        __asm__ volatile("csrw sstatus, %0" :: "r"(s) : "memory");
    }
    tf->sstatus |= (1UL << 18);

    switch (sysno) {
    case SYS_WRITE: {
        const char *buf = (const char *)tf->a0;
        unsigned long len = tf->a1;
        /* Direct console output before SUM-dependent buffer access */
        for (unsigned long i = 0; i < len; i++)
            console_putchar(buf[i]);
        tf->a0 = (long)len;
        tf->sepc += 4;
        break;
    }

    case SYS_EXIT: {
        struct proc *cur = sched_current();
        if (cur && cur->pid != 0) {
            sched_remove(cur);
            timerq_remove(cur);
            cur->state = PROC_ZOMBIE;
            cur->exit_code = (int)tf->a0;

            /* Wake up parent if it's waiting for us.
             * Set parent's return value in its saved_tf so
             * it sees the exit code when resumed. */
            if (cur->parent && cur->parent->waiting == cur->pid) {
                cur->parent->waiting = 0;
                cur->parent->saved_tf.a0 = cur->exit_code;
                if (cur->parent->state == PROC_BLOCKED) {
                    cur->parent->state = PROC_READY;
                    sched_enqueue(cur->parent);
                }
            }
        }
        /* If this is the initial process (started by loader), restore kernel */
        if (cur && cur->is_init) {
            loader_restore_kernel(tf);
        } else {
            /* Forked child: just reschedule */
            sched_block(tf);
        }
        break;
    }

    case SYS_YIELD: {
        tf->sepc += 4;
        sched_yield(tf);
        break;
    }

    case SYS_SLEEP: {
        long seconds = tf->a0;
        struct proc *cur = sched_current();
        tf->sepc += 4;
        if (cur && cur->pid != 0 && seconds > 0) {
            int wake_tick = (int)(clock_get_ticks() + (unsigned long)seconds * 10);
            cur->wakeup_tick = wake_tick;
            cur->state        = PROC_BLOCKED;
            timerq_add(cur);
            sched_block(tf);
        }
        break;
    }

    case SYS_FORK: {
        int pid = do_fork(tf);
        if (pid < 0) tf->a0 = -1;
        /* tf->a0 already set by do_fork; tf->sepc already advanced */
        break;
    }

    case SYS_WAITPID: {
        int cpid = (int)tf->a0;
        struct proc *cur = sched_current();
        struct proc *child = proc_find(cpid);
        if (!child || child->parent != cur) {
            tf->a0 = -1;
            tf->sepc += 4;
            break;
        }
        if (child->state == PROC_ZOMBIE) {
            /* Already exited: collect and return immediately */
            tf->a0 = child->exit_code;
            proc_free(child);
            tf->sepc += 4;
            break;
        }
        /* Child still alive: block until it exits.
         * sched_block saves tf and switches away; when the
         * child exits, SYS_EXIT sets parent->saved_tf.a0
         * and wakes us up.  We resume in user space with a0
         * containing the exit code. */
        tf->sepc += 4;
        cur->waiting = cpid;
        cur->state = PROC_BLOCKED;
        sched_block(tf);
        break;
    }

    case SYS_SEM_P: {
        /* a0 = user VA of semaphore counter */
        volatile int *sem_addr = (volatile int *)tf->a0;
        tf->sepc += 4;

        /* We need a kernel semaphore.  For now, use a simple
         * process-local counter via the user-space address as key.
         * Map user VA to a kernel semaphore by hashing the address. */
        extern struct semaphore *sem_lookup(unsigned long user_va);
        struct semaphore *s = sem_lookup((unsigned long)sem_addr);
        sem_P(s, tf);
        break;
    }

    case SYS_SEM_V: {
        volatile int *sem_addr = (volatile int *)tf->a0;
        tf->sepc += 4;
        extern struct semaphore *sem_lookup(unsigned long user_va);
        struct semaphore *s = sem_lookup((unsigned long)sem_addr);
        sem_V(s);
        break;
    }

    case SYS_READDIR: {
        char *buf = (char *)tf->a0;
        int sz    = (int)tf->a1;
        tf->sepc += 4;
        tf->a0 = fat32_readdir(buf, sz);
        break;
    }

    case SYS_READDIR2: {
        const char *path = (const char *)tf->a0;
        char *buf  = (char *)tf->a1;
        int sz     = (int)tf->a2;
        tf->sepc += 4;
        tf->a0 = fat32_readdir_path(path, buf, sz);
        break;
    }

    case SYS_OPEN: {
        const char *path = (const char *)tf->a0;
        tf->sepc += 4;
        /* Resolve path + extract file name */
        unsigned int dir_clus, fclus, fsize;
        /* Find the last / in path */
        const char *name = path, *slash = NULL;
        for (const char *s = path; *s; s++) if (*s == '/') { slash = s; name = s + 1; }
        /* Resolve directory part */
        if (slash && slash > path) {
            char dirpath[64]; int i;
            for (i = 0; i < (int)(slash - path) && i < 63; i++) dirpath[i] = path[i];
            dirpath[i] = '\0';
            extern int resolve_path(const char *, unsigned int *);
            if (resolve_path(dirpath, &dir_clus) != 0) { tf->a0 = -1; break; }
        } else {
            dir_clus = 2; /* root */
        }
        extern int fat32_lookup_in_dir(unsigned int, const char *, unsigned int *, unsigned int *);
        if (fat32_lookup_in_dir(dir_clus, name, &fclus, &fsize) == 0) {
            tf->a0 = (long)fclus;
            tf->a1 = (long)fsize;
        } else {
            tf->a0 = -1;
        }
        break;
    }

    case SYS_READ: {
        unsigned int clus = (unsigned int)tf->a0;
        char *buf  = (char *)tf->a1;
        int sz     = (int)tf->a2;
        tf->sepc += 4;
        tf->a0 = fat32_readfile(clus, 0xFFFFFFFF, buf, sz);
        break;
    }

    case SYS_EXEC: {
        /* Run embedded ELF by name — called from child process
         * after fork.  Load the ELF at 0x20000 and set tf_area
         * so the trap return srets directly into the program. */
        const char *path = (const char *)tf->a0;
        const char *name = path;
        for (const char *s = path; *s; s++) if (*s == '/') name = s + 1;
        char upname[16]; int ni;
        for (ni = 0; name[ni] && ni < 15; ni++)
            upname[ni] = (name[ni] >= 'a' && name[ni] <= 'z') ? name[ni] - 'a' + 'A' : name[ni];
        upname[ni] = 0;

        extern char _binary_build_hello_elf_start[], _binary_build_hello_elf_end[];
        extern char _binary_build_yielddemo_elf_start[], _binary_build_yielddemo_elf_end[];
        extern char _binary_build_sleepdemo_elf_start[], _binary_build_sleepdemo_elf_end[];
        extern char _binary_build_pingdemo_elf_start[], _binary_build_pingdemo_elf_end[];

        const char *ed = NULL; unsigned int esz = 0;

        if (ni==5 && upname[0]=='H' && upname[1]=='E' && upname[2]=='L' &&
            upname[3]=='L' && upname[4]=='O') {
            ed=_binary_build_hello_elf_start; esz=_binary_build_hello_elf_end-_binary_build_hello_elf_start;
        } else if (ni==9 && upname[0]=='Y' && upname[1]=='I' && upname[2]=='E' &&
            upname[3]=='L' && upname[4]=='D' && upname[5]=='D' && upname[6]=='E' &&
            upname[7]=='M' && upname[8]=='O') {
            ed=_binary_build_yielddemo_elf_start; esz=_binary_build_yielddemo_elf_end-_binary_build_yielddemo_elf_start;
        } else if (ni==9 && upname[0]=='S' && upname[1]=='L' && upname[2]=='E' &&
            upname[3]=='E' && upname[4]=='P' && upname[5]=='D' && upname[6]=='E' &&
            upname[7]=='M' && upname[8]=='O') {
            ed=_binary_build_sleepdemo_elf_start; esz=_binary_build_sleepdemo_elf_end-_binary_build_sleepdemo_elf_start;
        } else if (ni==8 && upname[0]=='P' && upname[1]=='I' && upname[2]=='N' &&
            upname[3]=='G' && upname[4]=='D' && upname[5]=='E' && upname[6]=='M' &&
            upname[7]=='O') {
            ed=_binary_build_pingdemo_elf_start; esz=_binary_build_pingdemo_elf_end-_binary_build_pingdemo_elf_start;
        }

        if (ed && esz > 0) {
            unsigned long entry;
            extern int load_elf_from_memory(const char *, unsigned int,
                                            unsigned long *);
            if (load_elf_from_memory(ed, esz, &entry) == 0) {
                /* Map stack pages above the child's BSS */
                extern void *alloc_page(void);
                extern int vm_map_page(unsigned long, unsigned long,
                                       unsigned long);
                void *pa;
                pa = alloc_page();
                if (pa) vm_map_page(0x22000UL, (unsigned long)pa,
                                    (1UL<<1)|(1UL<<2)|(1UL<<4));
                pa = alloc_page();
                if (pa) vm_map_page(0x23000UL, (unsigned long)pa,
                                    (1UL<<1)|(1UL<<2)|(1UL<<4));

                /* Set tf_area: sret directly into the new program */
                tf->sepc    = entry;
                tf->sp      = 0x23000UL;
                tf->sstatus = (tf->sstatus & ~0x100UL) | (1UL << 5);
                tf->a0      = 0;
            } else {
                tf->a0 = -1;
                tf->sepc += 4;
            }
        } else { tf->a0 = -1; tf->sepc += 4; }
        break;
    }
    case SYS_FSCK: {
        tf->sepc += 4;
        fat32_fsck();
        tf->a0 = 0;
        break;
    }

    case SYS_GETCHAR: {
        tf->sepc += 4;
        tf->a0 = console_getchar();
        break;
    }

    case SYS_DEVPLAN: {
        tf->sepc += 4;
        console_puts("\n--- Device Management Plan ---\n\n");
        kprintf("  [Layer 1]  kernel/hal/       - Hardware Abstraction Layer\n");
        kprintf("             PLIC, UART, SBI   (platform-specific MMIO)\n\n");
        kprintf("  [Layer 2]  kernel/dev/       - Device Registry & Drivers\n");
        kprintf("             device.c          - unified device registry\n");
        kprintf("             virtio_net.c      - virtio-net probe & init\n");
        kprintf("             blk.h/ramdisk.c    - block device layer\n\n");
        kprintf("  [Layer 3]  kernel/fs/        - Filesystem Layer\n");
        kprintf("             fat32.c           - FAT32 on block device\n");
        kprintf("             vfs.c             - Virtual Filesystem Switch\n\n");
        kprintf("  [Layer 4]  user/             - User Programs\n");
        kprintf("             ush               - shell (devplan/netdev)\n\n");
        kprintf("  Device Model: struct device (type/state/MMIO/IRQ)\n");
        kprintf("    Types: DEV_BLOCK(1) DEV_NET(2) DEV_CHAR(3)\n");
        kprintf("    States: EMPTY -> PROBED -> INIT -> READY\n\n");
        kprintf("  Network Device Path:\n");
        kprintf("    DTB/Platform -> probe -> device_register()\n");
        kprintf("    -> net_device alloc -> MAC read -> INIT state\n\n");
        kprintf("---------------------------------\n\n");
        tf->a0 = 0;
        break;
    }

    case SYS_NETDEV: {
        tf->sepc += 4;
        netdev_dump();
        tf->a0 = 0;
        break;
    }

    case SYS_NETINFO: {
        tf->sepc += 4;
        netdev_info();
        tf->a0 = 0;
        break;
    }

    case SYS_NETSTAT: {
        tf->sepc += 4;
        netdev_stats();
        tf->a0 = 0;
        break;
    }

    case SYS_NETTEST: {
        tf->sepc += 4;
        netdev_selftest();
        tf->a0 = 0;
        break;
    }

    case SYS_IPCONFIG: {
        /* a0 = ip string ptr, a1 = mask string ptr */
        const char *ip_str  = (const char *)tf->a0;
        const char *msk_str = (const char *)tf->a1;
        unsigned char ip[4], mask[4];
        int i;
        tf->sepc += 4;

        /* Parse IP: "10.0.2.15" */
        for (i = 0; i < 4; i++) {
            unsigned int v = 0;
            while (*ip_str >= '0' && *ip_str <= '9')
                v = v * 10 + (unsigned int)(*ip_str++ - '0');
            if (*ip_str == '.') ip_str++;
            ip[i] = (unsigned char)(v & 0xFF);
        }
        for (i = 0; i < 4; i++) {
            unsigned int v = 0;
            while (*msk_str >= '0' && *msk_str <= '9')
                v = v * 10 + (unsigned int)(*msk_str++ - '0');
            if (*msk_str == '.') msk_str++;
            mask[i] = (unsigned char)(v & 0xFF);
        }
        net_ipconfig(ip, mask);
        tf->a0 = 0;
        break;
    }

    case SYS_PING: {
        /* a0 = ip string ptr, a1 = count */
        const char *dst_str = (const char *)tf->a0;
        long count = tf->a1;
        unsigned char dst[4];
        int i;
        tf->sepc += 4;

        if (count <= 0) count = 1;
        if (count > 10) count = 10;

        for (i = 0; i < 4; i++) {
            unsigned int v = 0;
            while (*dst_str >= '0' && *dst_str <= '9')
                v = v * 10 + (unsigned int)(*dst_str++ - '0');
            if (*dst_str == '.') dst_str++;
            dst[i] = (unsigned char)(v & 0xFF);
        }
        tf->a0 = net_ping(dst, (int)count);
        break;
    }

    case SYS_DEVDIAG: {
        tf->sepc += 4;
        net_diag_dump();
        tf->a0 = 0;
        break;
    }

    case SYS_NETFUTURE: {
        tf->sepc += 4;
        net_future_dump();
        tf->a0 = 0;
        break;
    }

    default:
        kprintf("[SYSCALL] Unknown syscall %ld from user (a0=%lx a1=%lx)\n",
                sysno, tf->a0, tf->a1);
        tf->a0 = -1;
        tf->sepc += 4;
        break;
    }
}

/* --- Helpers --- */

static void trap_print_info(const char *type, struct trap_frame *tf)
{
    kprintf("\n");
    kprintf("--- Trap Information ---\n");
    kprintf("  Type   : %s\n", type);
    kprintf("  scause : 0x%lx (%ld)\n", tf->scause, tf->scause);
    kprintf("  sepc   : 0x%lx\n", tf->sepc);
    kprintf("  stval  : 0x%lx\n", tf->stval);
    kprintf("  sstatus: 0x%lx\n", tf->sstatus);
    kprintf("------------------------\n");
    kprintf("\n");
}
