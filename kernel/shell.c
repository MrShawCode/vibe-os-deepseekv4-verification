/*
 * MyVibeOS Kernel Shell
 *
 * A minimal interactive shell running in S-mode.
 * All I/O goes through OpenSBI console.
 *
 * Commands:
 *   help          - Display available commands
 *   halt          - Shutdown the machine
 *   dmesg         - Display boot and kernel log
 *   trapinfo      - Show trap configuration and supported types
 *   exptest       - Trigger a controlled exception to test trap handling
 *   irqstat       - Show IRQ subsystem status
 *   ticks         - Show clock tick counter and timer info
 *   raminfo       - Show RAM and page allocator info
 *   simplememtest - Allocate 4 pages then free them in reverse order
 *   paging        - Show Sv39 page table configuration and paging status
 *   heaptest       - Allocate/free 7 small objects to test kernel heap
 *   psmodel        - Show process model design summary
 *   uappinfo       - Show info about the embedded user application
 *   loadtest       - Load and run the embedded hello-world user program
 */

#include "shell.h"
#include "log.h"
#include "hal/console.h"
#include "hal/sbi.h"
#include "irq.h"
#include "clock.h"
#include "mm/page.h"
#include "mm/dtbrsrv.h"
#include "mm/vm.h"
#include "mm/heap.h"
#include "proc/proc.h"
#include "proc/loader.h"
#include "proc/sched.h"
#include "proc/timerq.h"
#include "dev/blk.h"
#include "dev/device.h"
#include "dev/netdev.h"
#include "fs/fat32.h"
#include "fs/vfs.h"

#define PROMPT     "mysh> "
#define BUF_SIZE   128

static int  my_strcmp(const char *a, const char *b);
static void shell_readline(char *buf, int size);
static void cmd_raminfo(void);
static void cmd_simplememtest(void);
static void cmd_heaptest(void);
static void cmd_uappinfo(void);

void shell_run(void)
{
    char buf[BUF_SIZE];

    kprintf("MyVibeOS Kernel Shell\n");
    kprintf("Type 'help' for available commands.\n");

    for (;;) {
        console_puts(PROMPT);
        shell_readline(buf, BUF_SIZE);

        if (my_strcmp(buf, "help") == 0) {
            kprintf(
                "\n"
                "Available commands:\n"
                "  help          - Show this help message\n"
                "  halt          - Shutdown the QEMU virtual machine\n"
                "  dmesg         - Display boot and kernel runtime log\n"
                "  trapinfo      - Show trap configuration and supported types\n"
                "  exptest       - Trigger a breakpoint exception to test trap handling\n"
                "  irqstat       - Show IRQ subsystem status and registered handlers\n"
                "  ticks         - Show clock tick counter and timer summary\n"
                "  raminfo       - Show RAM layout and page allocator status\n"
                "  simplememtest - Allocate/free 4 pages to test the page allocator\n"
                "  paging        - Show Sv39 page table and paging status\n"
                "  heaptest       - Allocate and free 7 objects to test the kernel heap\n"
                "  psmodel        - Show process model design summary\n"
                "  uappinfo       - Show info about the embedded user ELF program\n"
                "  loadtest       - Load and run the yielddemo user program\n"
                "  ps             - List all processes and their states\n"
                "  schedinfo      - Show scheduler statistics and config\n"
                "  timerqueue     - Show the kernel timer queue\n"
                "  blkstat        - Show block device status\n"
                "  fatinfo        - Show FAT32 volume and root directory\n"
                "  mounts         - Show mounted filesystems\n"
                "  tree           - Show directory tree\n"
                "  devplan        - Show device management architecture\n"
                "  netdev         - Show registered network devices\n"
                "  fsck           - Check FAT32 filesystem consistency\n"
                "\n"
            );
        } else if (my_strcmp(buf, "halt") == 0) {
            kprintf("Shutting down...\n");
            sbi_shutdown();
            for (;;) {}
        } else if (my_strcmp(buf, "dmesg") == 0) {
            log_dump();
        } else if (my_strcmp(buf, "trapinfo") == 0) {
            kprintf(
                "\n"
                "--- Trap Configuration ---\n"
                "Entry mode      : Direct (stvec low bits = 00)\n"
                "Trap path       : entry.S (unified) -> trap.c (dispatch)\n"
                "\n"
                "Supported exception types (dispatched in S-mode):\n"
                "  scause = 0  : Instruction Address Misaligned\n"
                "  scause = 2  : Illegal Instruction\n"
                "  scause = 3  : Breakpoint\n"
                "  scause = 5  : Load Access Fault\n"
                "  scause = 7  : Store/AMO Access Fault\n"
                "  scause = 8  : Environment Call from U-mode\n"
                "  scause = 12 : Instruction Page Fault\n"
                "  scause = 13 : Load Page Fault\n"
                "  scause = 15 : Store/AMO Page Fault\n"
                "\n"
                "Supported interrupt types (dispatched in S-mode):\n"
                "  scause = 0x8000000000000005 : Supervisor Timer IRQ\n"
                "  scause = 0x8000000000000009 : Supervisor External IRQ\n"
                "\n"
                "CSRs saved per trap: sepc, sstatus, scause, stval\n"
                "GPRs saved per trap: x1-x31 (all general-purpose registers)\n"
                "\n"
            );
        } else if (my_strcmp(buf, "exptest") == 0) {
            kprintf("Triggering breakpoint exception (ebreak)...\n");
            __asm__ volatile (".4byte 0x00100073");  /* ebreak */
            kprintf("Returned from breakpoint trap successfully.\n");
        } else if (my_strcmp(buf, "irqstat") == 0) {
            irq_dump_info();
        } else if (my_strcmp(buf, "ticks") == 0) {
            clock_dump_info();
        } else if (my_strcmp(buf, "raminfo") == 0) {
            cmd_raminfo();
        } else if (my_strcmp(buf, "simplememtest") == 0) {
            cmd_simplememtest();
        } else if (my_strcmp(buf, "paging") == 0) {
            vm_dump_info();
        } else if (my_strcmp(buf, "heaptest") == 0) {
            cmd_heaptest();
        } else if (my_strcmp(buf, "psmodel") == 0) {
            proc_model_dump();
        } else if (my_strcmp(buf, "uappinfo") == 0) {
            cmd_uappinfo();
        } else if (my_strcmp(buf, "loadtest") == 0) {
            loader_run_embedded();
        } else if (my_strcmp(buf, "ps") == 0) {
            sched_ps();
        } else if (my_strcmp(buf, "schedinfo") == 0) {
            sched_info();
        } else if (my_strcmp(buf, "timerqueue") == 0) {
            timerq_dump((int)clock_get_ticks());
        } else if (my_strcmp(buf, "blkstat") == 0) {
            blk_dump_info();
        } else if (my_strcmp(buf, "fatinfo") == 0) {
            fat32_dump_info();
        } else if (my_strcmp(buf, "mounts") == 0) {
            vfs_mounts();
        } else if (my_strcmp(buf, "tree") == 0) {
            vfs_tree();
        } else if (my_strcmp(buf, "fsck") == 0) {
            fat32_fsck();
        } else if (my_strcmp(buf, "devplan") == 0) {
            kprintf("\n--- Device Management Plan ---\n");
            kprintf("\n");
            kprintf("  [Layer 1]  kernel/hal/       - Hardware Abstraction Layer\n");
            kprintf("             PLIC, UART, SBI   (platform-specific MMIO access)\n");
            kprintf("\n");
            kprintf("  [Layer 2]  kernel/dev/       - Device Registry & Drivers\n");
            kprintf("             device.c          - unified device registry\n");
            kprintf("             netdev.c          - network device abstraction\n");
            kprintf("             virtio_net.c      - virtio-net probe & init\n");
            kprintf("             blk.h / ramdisk.c  - block device layer\n");
            kprintf("\n");
            kprintf("  [Layer 3]  kernel/fs/        - Filesystem Layer\n");
            kprintf("             fat32.c           - FAT32 on block device\n");
            kprintf("             vfs.c             - Virtual Filesystem Switch\n");
            kprintf("\n");
            kprintf("  [Layer 4]  user/             - User Programs\n");
            kprintf("             ush               - shell (devplan / netdev)\n");
            kprintf("\n");
            kprintf("  Device Model:\n");
            kprintf("    - Unified struct device (type, state, MMIO base, IRQ)\n");
            kprintf("    - Static registry array (MAX_DEVICES=%d)\n", MAX_DEVICES);
            kprintf("    - Types: DEV_BLOCK(1), DEV_NET(2), DEV_CHAR(3)\n");
            kprintf("    - States: EMPTY -> PROBED -> INIT -> READY\n");
            kprintf("\n");
            kprintf("  Network Device Path:\n");
            kprintf("    DTB/Platform → virtio_net.c probe → device_register()\n");
            kprintf("    → net_device alloc → MAC read → INIT state\n");
            kprintf("\n");
            kprintf("---------------------------------\n\n");
        } else if (my_strcmp(buf, "netdev") == 0) {
            netdev_dump();
        } else if (buf[0] != '\0') {
            kprintf("Unknown command: '%s'\n"
                    "Type 'help' for available commands.\n", buf);
        }
    }
}

static void cmd_raminfo(void)
{
    kprintf("\n--- RAM Information ---\n");
    kprintf("RAM base       : 0x%lx\n", page_get_ram_base());
    kprintf("RAM size       : %lu MB (%lu bytes)\n",
            page_get_ram_size() / (1024 * 1024), page_get_ram_size());
    kprintf("Kernel image   : 0x%lx - 0x%lx (%lu KB)\n",
            page_get_kernel_start(), page_get_kernel_end(),
            (page_get_kernel_end() - page_get_kernel_start()) / 1024);
    kprintf("Page size      : %d bytes\n", PAGE_SIZE);
    kprintf("Managed region : 0x%lx - 0x%lx\n",
            page_get_region_start(), page_get_region_end());
    kprintf("Total pages    : %lu\n", page_get_total());
    kprintf("Free pages     : %lu\n", page_get_free());
    kprintf("-----------------------\n\n");
}

static void cmd_simplememtest(void)
{
    void *p[4];
    int i;

    kprintf("\n--- Simple Memory Test ---\n");
    kprintf("Allocating 4 pages...\n");

    for (i = 0; i < 4; i++) {
        p[i] = alloc_page();
        if (p[i] == (void *)0) {
            kprintf("  FAIL: alloc_page() returned NULL on page %d\n", i + 1);
            /* Free any already-allocated pages before bailing */
            for (int j = 0; j < i; j++) free_page(p[j]);
            return;
        }
        kprintf("  page %d allocated @ 0x%lx\n", i + 1, (unsigned long)p[i]);
    }

    kprintf("\nFreeing pages in reverse order...\n");
    for (i = 3; i >= 0; i--) {
        free_page(p[i]);
        kprintf("  page %d freed (0x%lx)\n", i + 1, (unsigned long)p[i]);
    }

    kprintf("\nAll 4 pages allocated and freed successfully.\n");
    kprintf("Free pages after test: %lu\n", page_get_free());
    kprintf("------------------------------\n\n");
}

static void cmd_heaptest(void)
{
    /* Sizes to test (7 sizes as specified) */
    unsigned long sizes[] = { 16, 24, 32, 48, 64, 96, 128 };
    void *ptrs[7];
    int i;

    kprintf("\n--- Kernel Heap Test ---\n");
    kprintf("Allocating 7 objects...\n");

    for (i = 0; i < 7; i++) {
        ptrs[i] = kmalloc(sizes[i]);
        if (ptrs[i] == (void *)0) {
            kprintf("  FAIL: kmalloc(%lu) returned NULL\n", sizes[i]);
            for (int j = 0; j < i; j++) kfree(ptrs[j]);
            return;
        }
        kprintf("  kmalloc(%lu) -> 0x%lx\n", sizes[i], (unsigned long)ptrs[i]);
    }

    kprintf("\nHeap status after allocations:\n");
    heap_dump_info();

    kprintf("\nFreeing objects in reverse order...\n");
    for (i = 6; i >= 0; i--) {
        kprintf("  kfree(0x%lx)  [was %lu bytes]\n",
                (unsigned long)ptrs[i], sizes[i]);
        kfree(ptrs[i]);
    }

    kprintf("\nHeap status after frees:\n");
    heap_dump_info();

    kprintf("All 7 objects allocated and freed successfully.\n");
    kprintf("------------------------------\n\n");
}

/*
 * Embedded user ELF binary symbols (generated by objcopy -I binary).
 */
extern char _binary_build_user_elf_start[];
extern char _binary_build_user_elf_end[];

/* Minimal ELF64 header definitions for parsing */
typedef struct {
    unsigned char  e_ident[16];
    unsigned short e_type;
    unsigned short e_machine;
    unsigned int   e_version;
    unsigned long  e_entry;
    unsigned long  e_phoff;
    unsigned long  e_shoff;
    unsigned int   e_flags;
    unsigned short e_ehsize;
    unsigned short e_phentsize;
    unsigned short e_phnum;
    unsigned short e_shentsize;
    unsigned short e_shnum;
    unsigned short e_shstrndx;
} __attribute__((packed)) Elf64_Ehdr;

#define ELFMAG0   0x7f
#define ELFMAG1   'E'
#define ELFMAG2   'L'
#define ELFMAG3   'F'
#define ELFCLASS64 2
#define ET_EXEC   2
#define EM_RISCV  243

static void cmd_uappinfo(void)
{
    Elf64_Ehdr *ehdr = (Elf64_Ehdr *)_binary_build_user_elf_start;
    unsigned long size = (unsigned long)_binary_build_user_elf_end
                       - (unsigned long)_binary_build_user_elf_start;
    int valid = 0;

    if (ehdr->e_ident[0] == ELFMAG0 &&
        ehdr->e_ident[1] == ELFMAG1 &&
        ehdr->e_ident[2] == ELFMAG2 &&
        ehdr->e_ident[3] == ELFMAG3 &&
        ehdr->e_ident[4] == ELFCLASS64) {
        valid = 1;
    }

    kprintf("\n--- Embedded User Application Info ---\n");
    kprintf("Name            : hello (hello world)\n");
    kprintf("ELF format      : %s\n", valid ? "VALID" : "INVALID");
    kprintf("Total size      : %lu bytes\n", size);

    if (valid) {
        const char *type_str = "UNKNOWN";
        if (ehdr->e_type == ET_EXEC) type_str = "ET_EXEC (executable)";

        const char *mach_str = "UNKNOWN";
        if (ehdr->e_machine == EM_RISCV) mach_str = "EM_RISCV (RISC-V)";

        kprintf("ELF type        : %d (%s)\n", ehdr->e_type, type_str);
        kprintf("ELF machine     : %d (%s)\n", ehdr->e_machine, mach_str);
        kprintf("Entry point     : 0x%lx\n", ehdr->e_entry);
        kprintf("Prog hdr offset : 0x%lx (%lu phdrs)\n",
                ehdr->e_phoff, (unsigned long)ehdr->e_phnum);
        kprintf("Sect hdr offset : 0x%lx (%lu shdrs)\n",
                ehdr->e_shoff, (unsigned long)ehdr->e_shnum);
        kprintf("Flags           : 0x%lx\n", (unsigned long)ehdr->e_flags);
    }

    kprintf("Loaded in kernel: 0x%lx - 0x%lx\n",
            (unsigned long)_binary_build_user_elf_start,
            (unsigned long)_binary_build_user_elf_end);
    kprintf("Status          : embedded, NOT executed yet\n");
    kprintf("------------------------------------------\n\n");
}

static void shell_readline(char *buf, int size)
{
    int pos = 0;

    for (;;) {
        int c = console_getchar();
        if (c < 0)
            continue;

        if (c == '\r' || c == '\n') {
            console_putchar('\n');
            break;
        } else if (c == '\b' || c == 0x7f) {
            if (pos > 0) {
                pos--;
                console_puts("\b \b");
            }
        } else if (pos < size - 1) {
            buf[pos++] = (char)c;
            console_putchar(c);
        }
    }

    buf[pos] = '\0';
}

static int my_strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}
