/*
 * MyVibeOS Ramdisk Block Device
 *
 * Reads from an in-memory FAT32 image embedded in the kernel binary.
 * Write support is deferred (read-only ramdisk).
 */

#include "blk.h"
#include "../log.h"

/* Embedded disk image symbols (from objcopy) */
extern char _binary_build_disk_img_start[];
extern char _binary_build_disk_img_end[];

static int blk_ready = 0;
static unsigned long total_sectors;
static unsigned char *disk_data;  /* mutable for writes */

void blk_init(void)
{
    unsigned long size = (unsigned long)_binary_build_disk_img_end
                       - (unsigned long)_binary_build_disk_img_start;

    disk_data = (unsigned char *)_binary_build_disk_img_start;
    total_sectors = size / SECTOR_SIZE;

    kprintf("Ramdisk: %lu bytes, %lu sectors (%lu KiB)\n",
            size, total_sectors, size / 1024);
    blk_ready = 1;
}

int blk_read(unsigned long sector, unsigned long count, void *buf)
{
    unsigned long offset, size;

    if (!blk_ready || sector + count > total_sectors) return -1;

    offset = sector * SECTOR_SIZE;
    size   = count * SECTOR_SIZE;

    unsigned long i;
    for (i = 0; i < size; i++)
        ((unsigned char *)buf)[i] = disk_data[offset + i];

    return 0;
}

int blk_write(unsigned long sector, unsigned long count, const void *buf)
{
    unsigned long offset, size;
    if (!blk_ready || sector + count > total_sectors) return -1;

    offset = sector * SECTOR_SIZE;
    size   = count * SECTOR_SIZE;

    unsigned long i;
    for (i = 0; i < size; i++)
        disk_data[offset + i] = ((const unsigned char *)buf)[i];

    return 0;
}

unsigned long blk_total_sectors(void)
{
    return total_sectors;
}

void blk_dump_info(void)
{
    unsigned long size = total_sectors * SECTOR_SIZE;

    kprintf("\n--- Block Device Status ---\n");
    kprintf("Type            : ramdisk (embedded)\n");
    kprintf("Status          : %s\n", blk_ready ? "READY" : "NOT READY");
    kprintf("Disk size       : %lu KiB (%lu sectors)\n",
            size / 1024, total_sectors);
    kprintf("Sector size     : %d bytes\n", SECTOR_SIZE);
    kprintf("\nFilesystem layers:\n");
    kprintf("  Block dev (now) : ramdisk → blk_read / blk_write\n");
    kprintf("  FAT32 (active)  : mounted on ramdisk\n");
    kprintf("  VFS (future)    : unified file interface\n");
    kprintf("----------------------------\n\n");
}
