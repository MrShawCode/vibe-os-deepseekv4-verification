/*
 * MyVibeOS Platform Info
 *
 * Initialises the global platform_info struct from DTB and
 * compile-time constants.  Drivers use plat.xxx instead of
 * scattered #defines.
 */

#include "platform.h"
#include "../log.h"

struct platform_info plat;

void platform_init(unsigned long dtb_addr)
{
    int i;

    plat.dtb_addr = dtb_addr;
    plat.ram_base = PLAT_RAM_BASE;
    plat.ram_size = 0;

    for (i = 0; i < 8; i++) {
        plat.virtio_present[i] = 0;
        plat.virtio_ids[i] = 0;
    }

    kprintf("  Platform info initialised (QEMU riscv64 virt)\n");
}
