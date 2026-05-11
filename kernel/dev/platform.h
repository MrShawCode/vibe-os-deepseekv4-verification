/*
 * MyVibeOS Platform Constants (QEMU riscv64 virt)
 *
 * All platform-specific MMIO base addresses, IRQ numbers, and
 * DTB-derived values are centralized here.  Drivers reference
 * these symbols instead of hardcoding addresses.
 *
 * When adding a new device: add its MMIO base and IRQ here,
 * then reference from the driver.
 */

#ifndef _PLATFORM_H
#define _PLATFORM_H

/* --- RAM --- */
#define PLAT_RAM_BASE       0x80000000UL

/* --- PLIC --- */
#define PLAT_PLIC_BASE      0x0c000000UL
#define PLAT_PLIC_SIZE      0x00400000UL   /* 4 MB */
#define PLAT_PLIC_NDEV       53

/* --- UART (NS16550 compatible) --- */
#define PLAT_UART0_BASE     0x10000000UL

/* --- virtio MMIO transport slots --- */
#define PLAT_VIRTIO_MMIO_BASE  0x10008000UL  /* highest-priority slot */
#define PLAT_VIRTIO_MMIO_STRIDE  0x1000UL    /* distance between slots */
#define PLAT_VIRTIO_MMIO_SLOTS    8           /* number of MMIO slots */

/* Individual virtio MMIO bases (slot 0 = highest priority) */
#define PLAT_VIRTIO0_BASE   (PLAT_VIRTIO_MMIO_BASE)
#define PLAT_VIRTIO1_BASE   (PLAT_VIRTIO0_BASE - PLAT_VIRTIO_MMIO_STRIDE)
#define PLAT_VIRTIO2_BASE   (PLAT_VIRTIO1_BASE - PLAT_VIRTIO_MMIO_STRIDE)
#define PLAT_VIRTIO3_BASE   (PLAT_VIRTIO2_BASE - PLAT_VIRTIO_MMIO_STRIDE)
#define PLAT_VIRTIO4_BASE   (PLAT_VIRTIO3_BASE - PLAT_VIRTIO_MMIO_STRIDE)
#define PLAT_VIRTIO5_BASE   (PLAT_VIRTIO4_BASE - PLAT_VIRTIO_MMIO_STRIDE)
#define PLAT_VIRTIO6_BASE   (PLAT_VIRTIO5_BASE - PLAT_VIRTIO_MMIO_STRIDE)
#define PLAT_VIRTIO7_BASE   (PLAT_VIRTIO6_BASE - PLAT_VIRTIO_MMIO_STRIDE)

/* --- IRQ assignments --- */
#define PLAT_IRQ_VIRTIO0    41   /* highest-priority virtio slot */
#define PLAT_IRQ_VIRTIO1    42
#define PLAT_IRQ_VIRTIO2    43
#define PLAT_IRQ_VIRTIO3    44
#define PLAT_IRQ_VIRTIO4    45
#define PLAT_IRQ_VIRTIO5    46
#define PLAT_IRQ_VIRTIO6    47
#define PLAT_IRQ_VIRTIO7    48
#define PLAT_IRQ_UART0      10

/* --- virtio Device IDs --- */
#define VIRTIO_DEV_NET       1
#define VIRTIO_DEV_BLK       2
#define VIRTIO_DEV_CONSOLE   3
#define VIRTIO_DEV_ENTROPY   4
#define VIRTIO_DEV_GPU       16
#define VIRTIO_DEV_INPUT     18

/* --- DTB-derived values (cache after probe) --- */
struct platform_info {
    unsigned long   dtb_addr;
    unsigned long   ram_base;
    unsigned long   ram_size;
    int             virtio_present[8];  /* which MMIO slots have devices */
    int             virtio_ids[8];      /* device IDs at each slot */
};

/* Global platform info, populated by start.c */
extern struct platform_info plat;

void platform_init(unsigned long dtb_addr);

#endif /* _PLATFORM_H */
