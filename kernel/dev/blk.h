/*
 * MyVibeOS Block Device Layer
 *
 * Provides sector-level read/write over virtio-blk.
 * 64 MiB fixed disk, 512-byte sectors.
 */

#ifndef _BLK_H
#define _BLK_H

#define SECTOR_SIZE  512
#define DISK_SECTORS (64 * 1024 * 1024 / SECTOR_SIZE)  /* 131072 sectors */

/* Initialise the block device */
void blk_init(void);

/* Read `count` sectors starting at `sector` into `buf` */
int  blk_read(unsigned long sector, unsigned long count, void *buf);

/* Write `count` sectors starting at `sector` from `buf` */
int  blk_write(unsigned long sector, unsigned long count, const void *buf);

/* Get total disk size in sectors */
unsigned long blk_total_sectors(void);

/* Show block device status (for 'blkstat' shell command) */
void blk_dump_info(void);

#endif /* _BLK_H */
