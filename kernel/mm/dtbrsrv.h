/*
 * MyVibeOS DTB RAM Discovery
 *
 * Reads the Device Tree Blob passed by OpenSBI (a1) to determine
 * the physical RAM base and size on QEMU riscv64 virt.
 *
 * Fallback: if DTB parsing fails, uses a compile-time default.
 */

#ifndef _DTBRSRV_H
#define _DTBRSRV_H

/* Result of DTB RAM probing */
typedef struct {
    int  valid;              /* 1 if DTB parsed successfully */
    unsigned long dtb_addr;  /* DTB physical address */
    unsigned long ram_base;  /* RAM base address (from /memory reg) */
    unsigned long ram_size;  /* RAM size in bytes */
} dtb_ram_info_t;

/*
 * Parse DTB at `dtb_addr` to extract RAM information.
 * Returns a dtb_ram_info_t with valid=1 on success.
 * On failure, valid=0 and fallback values are used.
 */
dtb_ram_info_t dtb_probe_ram(unsigned long dtb_addr);

/* Print a summary of the DTB RAM probe result. */
void dtb_dump_info(const dtb_ram_info_t *info);

#endif /* _DTBRSRV_H */
