/*
 * MyVibeOS FAT32 (teaching subset)
 *
 * Capabilities:
 *   - Read BPB and volume info
 *   - Parse root directory and list entries
 *   - Read regular files (follow FAT cluster chain)
 *   - Create directories
 *
 * Deferred: write, delete, long file names
 */

#ifndef _FAT32_H
#define _FAT32_H

/* BPB offsets (from sector 0) */
#define BPB_BYTES_PER_SEC    0x0B   /* u16 */
#define BPB_SEC_PER_CLUS     0x0D   /* u8  */
#define BPB_RESERVED_SEC     0x0E   /* u16 */
#define BPB_NUM_FATS         0x10   /* u8  */
#define BPB_TOTAL_SEC_16     0x13   /* u16 */
#define BPB_TOTAL_SEC_32     0x20   /* u32 */
#define BPB_SEC_PER_FAT      0x24   /* u32 (FAT32) */
#define BPB_ROOT_CLUS        0x2C   /* u32 (FAT32) */
#define BPB_FSINFO_SEC       0x30   /* u16 */
#define BPB_BACKUP_BOOT_SEC  0x32   /* u16 */
#define BPB_SIG              0x1FE  /* u16, must be 0xAA55 */

/* Directory entry (32 bytes) */
#define DIR_ENTRY_SIZE       32
#define DIR_NAME             0x00   /* 11 bytes (8.3) */
#define DIR_ATTR             0x0B   /* u8 */
#define DIR_FST_CLUS_HI      0x14   /* u16 */
#define DIR_FST_CLUS_LO      0x1A   /* u16 */
#define DIR_FILE_SIZE        0x1C   /* u32 */

/* Attributes */
#define ATTR_READ_ONLY  0x01
#define ATTR_HIDDEN     0x02
#define ATTR_SYSTEM     0x04
#define ATTR_VOLUME_ID  0x08
#define ATTR_DIRECTORY  0x10
#define ATTR_ARCHIVE    0x20
#define ATTR_LONG_NAME  0x0F

/* FAT32 special cluster values */
#define FAT_CLUSTER_FREE      0x00000000
#define FAT_CLUSTER_RESERVED  0x00000001
#define FAT_CLUSTER_BAD       0x0FFFFFF7
#define FAT_CLUSTER_EOF       0x0FFFFFF8  /* 0x0FFFFFF8 - 0x0FFFFFFF */

/* --- API --- */

/* Initialise FAT32 by reading BPB from the block device */
int fat32_init(void);

/* Show FAT32 volume and root directory info */
void fat32_dump_info(void);

/* List root directory entries */
void fat32_list_root(void);

/* Create a directory in the root directory */
int fat32_mkdir(const char *name);

/* File operations */
int  fat32_lookup(const char *name, unsigned int *out_clus, unsigned int *out_size);
int  fat32_readfile(unsigned int clus, unsigned int size, char *buf, int bufsz);
int  fat32_writefile(const char *name, const char *data, unsigned int size);
int  fat32_writefile_to(const char *dir, const char *name,
                        const char *data, unsigned int size);
int  fat32_readdir(char *buf, int bufsz);
int  fat32_readdir_path(const char *path, char *buf, int bufsz);
int  fat32_readdir_clus(unsigned int clus, char *buf, int bufsz);
int  fat32_lookup_in_dir(unsigned int dir_clus, const char *name,
                          unsigned int *out_clus, unsigned int *out_size);

/* fsck */
void fat32_fsck(void);

#endif /* _FAT32_H */
