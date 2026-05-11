/*
 * MyVibeOS Kernel Main Entry
 */

#include "../hal/console.h"
#include "../log.h"
#include "../shell.h"
#include "../trap/trap.h"
#include "../debug.h"
#include "../irq.h"
#include "../clock.h"
#include "../mm/dtbrsrv.h"
#include "../mm/page.h"
#include "../mm/vm.h"
#include "../mm/heap.h"
#include "../proc/proc.h"
#include "../proc/sched.h"
#include "../proc/loader.h"
#include "../dev/blk.h"
#include "../dev/device.h"
#include "../dev/netdev.h"
#include "../net/net.h"
#include "../fs/fat32.h"
#include "../fs/vfs.h"

void kernel_main(unsigned long hartid, unsigned long dtb_addr)
{
    dtb_ram_info_t ram_info;

    console_init();
    log_init();

    kprintf("\n==================================\n");
    kprintf("  MyVibeOS - RISC-V MacroKernel  \n");
    kprintf("==================================\n\n");
    kprintf("Booting...\n");
    kprintf("  HART ID    : %ld\n", hartid);
    kprintf("  DTB Address: 0x%lx\n", dtb_addr);
    kprintf("\n");

    kprintf("Probing RAM via DTB...\n");
    ram_info = dtb_probe_ram(dtb_addr);
    dtb_dump_info(&ram_info);
    kprintf("\n");

    kprintf("Initializing page allocator...\n");
    page_init(ram_info.ram_base, ram_info.ram_size);
    kprintf("\n");

    kprintf("Initializing virtual memory (Sv39)...\n");
    vm_init(ram_info.ram_base + ram_info.ram_size);
    kprintf("\n");

    kprintf("Initializing trap framework...\n");
    trap_init();
    kprintf("\n");

    kprintf("Initializing IRQ subsystem...\n");
    irq_init();
    kprintf("\n");

    kprintf("Initializing clock subsystem...\n");
    clock_init();
    kprintf("\n");

    kprintf("Initializing process model...\n");
    proc_init();
    kprintf("\n");

    kprintf("Initializing scheduler...\n");
    sched_init();
    kprintf("\n");

    kprintf("Initializing device registry...\n");
    device_init();
    kprintf("\n");

    kprintf("Probing virtio-net...\n");
    netdev_probe();
    kprintf("\n");

    kprintf("Initializing network stack...\n");
    net_init();
    kprintf("\n");

    kprintf("Initializing block device...\n");
    blk_init();
    kprintf("\n");

    kprintf("Mounting FAT32 filesystem...\n");
    if (fat32_init() == 0) {
        /* Create directories and populate /BIN with test programs */
        fat32_mkdir("BIN");
        fat32_mkdir("ETC");
        fat32_mkdir("TMP");

        extern char _binary_build_user_elf_start[];
        extern char _binary_build_user_elf_end[];
        extern char _binary_build_hello_elf_start[];
        extern char _binary_build_hello_elf_end[];
        unsigned int usz = (unsigned long)_binary_build_user_elf_end
                         - (unsigned long)_binary_build_user_elf_start;
        unsigned int hsz = (unsigned long)_binary_build_hello_elf_end
                         - (unsigned long)_binary_build_hello_elf_start;
        fat32_writefile_to("BIN", "USH",   _binary_build_user_elf_start, usz);
        fat32_writefile_to("BIN", "HELLO", _binary_build_hello_elf_start, hsz);
        fat32_writefile_to("BIN", "README","MyVibeOS /bin.\n", 15);
        fat32_writefile_to("ETC", "HOSTNAME","myvibeos\n", 9);

        kprintf("\nEnabling interrupts...\n");
        irq_enable_all();
        kprintf("\n");

        /* Launch user shell from embedded ELF for now */
        {
            extern char _binary_build_user_elf_start[];
            extern char _binary_build_user_elf_end[];
            unsigned int sz = (unsigned long)_binary_build_user_elf_end
                            - (unsigned long)_binary_build_user_elf_start;
            kprintf("Launching user shell from embedded ELF (%u bytes)...\n", sz);
            loader_run_elf(_binary_build_user_elf_start, sz, 0x13000UL);
            __asm__ volatile("csrsi sstatus, 2");  /* re-enable IRQs */
        }
    } else {
        kprintf("\nEnabling interrupts...\n");
        irq_enable_all();
        kprintf("\n");
    }

    /* Fallback: kernel shell */
    kprintf("Entering kernel shell (fallback)...\n\n");
    shell_run();
}
