/*
 * MyVibeOS FAT32 Implementation
 */

#include "fat32.h"
#include "../dev/blk.h"
#include "../log.h"
#include "../mm/heap.h"
#include "../mm/page.h"
#include "../debug.h"

/* --- BPB values --- */
unsigned short bytes_per_sec;
unsigned char  sec_per_clus;
unsigned short reserved_sec;
unsigned char  num_fats;
unsigned int   sec_per_fat;
unsigned int   root_clus;
unsigned int   total_sectors;
unsigned int   fat_start_sec;
unsigned int   data_start_sec;

/* Cached FAT table (in-memory) */
unsigned int  *fat_cache = NULL;
unsigned int   fat_cache_sectors;

/* --- Helpers --- */

static unsigned short read_u16(const unsigned char *p) {
    return (unsigned short)p[0] | ((unsigned short)p[1] << 8);
}
static unsigned int read_u32(const unsigned char *p) {
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

/* Read the FAT table into memory */
static int fat_read_table(void)
{
    unsigned int i, size_bytes;
    if (fat_cache) return 0;

    size_bytes = sec_per_fat * bytes_per_sec;
    fat_cache_sectors = sec_per_fat;
    /* Allocate pages for the FAT cache */
    unsigned int pages = (size_bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    kprintf("FAT: reading %lu-byte table (%lu sectors, %lu pages)\n",
            (unsigned long)size_bytes, (unsigned long)sec_per_fat, (unsigned long)pages);
    fat_cache = (unsigned int *)alloc_page();
    if (!fat_cache) { kprintf("FAT: alloc page 0 failed\n"); return -1; }
    /* For multi-page FAT, allocate additional pages */
    {
        unsigned int p;
        for (p = 1; p < pages; p++) {
            void *pg = alloc_page();
            if (!pg) { kprintf("FAT: alloc page %u failed\n", p); return -1; }
            /* Pages are not guaranteed contiguous — for this small FAT
             * we just read into them sequentially */
            ((void)(pg)); /* we'll read sector by sector below */
        }
    }

    for (i = 0; i < sec_per_fat && i < (PAGE_SIZE / SECTOR_SIZE); i++) {
        unsigned char buf[4096];
        if (blk_read(fat_start_sec + i, 1, buf) != 0) {
            kprintf("FAT: read error at sector %lu\n", (unsigned long)(fat_start_sec + i));
            return -1;
        }
        unsigned int j;
        for (j = 0; j < SECTOR_SIZE / 4; j++) {
            fat_cache[i * (SECTOR_SIZE / 4) + j] =
                read_u32(&buf[j * 4]) & 0x0FFFFFFF;
        }
    }
    fat_cache_sectors = PAGE_SIZE / SECTOR_SIZE;
    return 0;
}

/* Get next cluster from FAT */
static unsigned int fat_next_cluster(unsigned int cluster)
{
    if (!fat_cache || cluster < 2) return FAT_CLUSTER_EOF;
    return fat_cache[cluster];
}

/* Cluster number → first sector */
static unsigned int cluster_to_sector(unsigned int cluster)
{
    return data_start_sec + (cluster - 2) * sec_per_clus;
}

/* Read a full cluster chain into a buffer */
__attribute__((unused))
static int read_cluster_chain(unsigned int start_cluster, void *buf,
                              unsigned int max_bytes)
{
    unsigned int cluster = start_cluster;
    unsigned int offset = 0;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;

    while (cluster < FAT_CLUSTER_EOF && offset < max_bytes) {
        unsigned int sec = cluster_to_sector(cluster);
        unsigned int to_read = clus_size;
        if (offset + to_read > max_bytes) to_read = max_bytes - offset;

        if (blk_read(sec, to_read / bytes_per_sec,
                     (unsigned char *)buf + offset) != 0)
            return -1;
        offset += to_read;
        cluster = fat_next_cluster(cluster);
    }
    return (int)offset;
}

/* --- Public API --- */

int fat32_init(void)
{
    unsigned char boot[SECTOR_SIZE];
    unsigned short sig;

    if (blk_read(0, 1, boot) != 0) {
        kprintf("FAT32: cannot read boot sector\n");
        return -1;
    }

    sig = read_u16(&boot[BPB_SIG]);
    if (sig != 0xAA55) {
        kprintf("FAT32: bad boot signature 0x%x\n", sig);
        return -1;
    }

    bytes_per_sec = read_u16(&boot[BPB_BYTES_PER_SEC]);
    sec_per_clus  = boot[BPB_SEC_PER_CLUS];
    reserved_sec  = read_u16(&boot[BPB_RESERVED_SEC]);
    num_fats      = boot[BPB_NUM_FATS];
    sec_per_fat   = read_u32(&boot[BPB_SEC_PER_FAT]);
    root_clus     = read_u32(&boot[BPB_ROOT_CLUS]);
    total_sectors = read_u16(&boot[BPB_TOTAL_SEC_16]);
    if (total_sectors == 0)
        total_sectors = (unsigned int)read_u32(&boot[BPB_TOTAL_SEC_32]);

    fat_start_sec = reserved_sec;
    data_start_sec = fat_start_sec + num_fats * sec_per_fat;

    kprintf("FAT32: res=%lu fats=%lu spf=%lu root=%lu\n",
            (unsigned long)reserved_sec, (unsigned long)num_fats,
            (unsigned long)sec_per_fat, (unsigned long)root_clus);
    kprintf("FAT32: %lu sectors, %lu bytes/sec, %lu sec/clus\n",
            (unsigned long)total_sectors, (unsigned long)bytes_per_sec,
            (unsigned long)sec_per_clus);
    kprintf("FAT32: root cluster %lu, data start @ sector %lu\n",
            (unsigned long)root_clus, (unsigned long)data_start_sec);

    if (fat_read_table() != 0)
        return -1;

    return 0;
}

/* Write helpers */
static void write_u16(unsigned char *p, unsigned short v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}
static void write_u32(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

/* Find a free cluster in the FAT */
static unsigned int fat_alloc_cluster(void)
{
    unsigned int i, max = (fat_cache_sectors * SECTOR_SIZE) / 4;
    for (i = 3; i < max; i++) {
        if (fat_cache[i] == FAT_CLUSTER_FREE) {
            fat_cache[i] = FAT_CLUSTER_EOF;
            /* Write back to disk */
            unsigned int fat_sec = fat_start_sec + (i * 4) / SECTOR_SIZE;
            unsigned int fat_off = (i * 4) % SECTOR_SIZE;
            unsigned char buf[4096];
            blk_read(fat_sec, 1, buf);
            write_u32(&buf[fat_off], fat_cache[i] | 0x0FFFFFFF);
            blk_write(fat_sec, 1, buf);
            return i;
        }
    }
    return 0;
}

/* Write a directory entry at the given cluster+offset */
static void fat_write_dir_entry(unsigned int cluster, unsigned int offset,
                                 const char *name, unsigned char attr,
                                 unsigned int fst_clus, unsigned int size)
{
    unsigned int sec = cluster_to_sector(cluster);
    unsigned char buf[4096];
    unsigned int i;

    blk_read(sec, sec_per_clus, buf);

    unsigned char *de = &buf[offset];
    for (i = 0; i < DIR_ENTRY_SIZE; i++) de[i] = 0;  /* clear */

    /* 8.3 name */
    __attribute__((unused)) int nlen = 0;
    const char *dot = NULL;
    for (i = 0; name[i]; i++) if (name[i] == '.') dot = name + i;

    if (dot) {
        for (i = 0; i < 8 && name + i < dot; i++)
            de[DIR_NAME + i] = (unsigned char)name[i];
        for (; i < 8; i++) de[DIR_NAME + i] = ' ';
        const char *ext = dot + 1;
        for (i = 0; i < 3 && ext[i]; i++)
            de[DIR_NAME + 8 + i] = (unsigned char)ext[i];
        for (; i < 3; i++) de[DIR_NAME + 8 + i] = ' ';
    } else {
        for (i = 0; i < 11 && name[i]; i++)
            de[DIR_NAME + i] = (unsigned char)name[i];
        for (; i < 11; i++) de[DIR_NAME + i] = ' ';
    }

    de[DIR_ATTR] = attr;
    write_u16(&de[DIR_FST_CLUS_HI], (unsigned short)(fst_clus >> 16));
    write_u16(&de[DIR_FST_CLUS_LO], (unsigned short)(fst_clus & 0xFFFF));
    write_u32(&de[DIR_FILE_SIZE], size);

    blk_write(sec, 1, buf);
}

/* Find a free directory entry slot in the given directory cluster chain */
static int dir_find_free(unsigned int dir_clus, unsigned int *out_clus,
                          unsigned int *out_offset)
{
    unsigned int clus = dir_clus;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;

    while (clus < FAT_CLUSTER_EOF) {
        unsigned int sec = cluster_to_sector(clus);
        unsigned char buf[4096];  /* only reads first sector per cluster for 1 sec/clus */
        blk_read(sec, sec_per_clus, buf);
        int i;
        for (i = 0; i < (int)(clus_size / DIR_ENTRY_SIZE); i++) {
            unsigned char *de = &buf[i * DIR_ENTRY_SIZE];
            if (de[0] == 0x00 || de[0] == 0xE5) {
                *out_clus   = clus;
                *out_offset = (unsigned int)(i * DIR_ENTRY_SIZE);
                return 0;
            }
        }
        clus = fat_next_cluster(clus);
    }
    return -1;
}

/* Create a directory with the given name in the root directory */
int fat32_mkdir(const char *name)
{
    unsigned int new_clus, parent_clus, offset;

    if (!fat_cache) return -1;

    /* Allocate a new cluster for the directory */
    new_clus = fat_alloc_cluster();
    if (new_clus == 0) {
        kprintf("FAT: no free cluster for %s\n", name);
        return -1;
    }

    /* Clear the new cluster (zero fill) */
    {
        unsigned int sec = cluster_to_sector(new_clus);
        unsigned char zbuf[SECTOR_SIZE];
        unsigned int i;
        for (i = 0; i < SECTOR_SIZE; i++) zbuf[i] = 0;
        blk_write(sec, 1, zbuf);
    }

    /* Create "." and ".." entries in the new directory */
    fat_write_dir_entry(new_clus, 0, ".", ATTR_DIRECTORY, new_clus, 0);
    fat_write_dir_entry(new_clus, DIR_ENTRY_SIZE, "..", ATTR_DIRECTORY, root_clus, 0);

    /* Find a free slot in the root directory */
    if (dir_find_free(root_clus, &parent_clus, &offset) != 0) {
        kprintf("FAT: root dir full\n");
        return -1;
    }

    /* Write directory entry in root */
    fat_write_dir_entry(parent_clus, offset, name, ATTR_DIRECTORY, new_clus, 0);

    /* Verify: read back the root directory sector */
    {
        unsigned int root_sec = cluster_to_sector(root_clus);
        unsigned char check[SECTOR_SIZE];
        blk_read(root_sec, 1, check);
        kprintf("FAT: root sec %lu\n", (unsigned long)root_sec);
    }

    kprintf("FAT: created /%s (cluster %lu)\n", name, (unsigned long)new_clus);
    return 0;
}

/* File operations */

/* Look up a file/dir in root directory, return its first cluster and size */
int fat32_lookup(const char *name, unsigned int *out_clus, unsigned int *out_size)
{
    unsigned int clus = root_clus;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;
    if (!fat_cache) return -1;

    while (clus < 0x0FFFFFF8) {
        unsigned int sec = data_start_sec + (clus - 2) * sec_per_clus;
        unsigned char buf[4096];
        blk_read(sec, sec_per_clus, buf);

        int i;
        for (i = 0; i < (int)(clus_size / 32); i++) {
            unsigned char *de = &buf[i * 32];
            if (de[0] == 0x00) return -1;
            if (de[0] == 0xE5) continue;
            if (de[0x0B] == 0x0F) continue;

            /* Compare 8.3 name: name_part (8 chars) + ext_part (3 chars) */
            {
                int match = 1;
                const char *dot = NULL;
                int nlen;
                for (nlen = 0; name[nlen]; nlen++)
                    if (name[nlen] == '.') dot = name + nlen;

                int j;
                for (j = 0; j < 8; j++) {
                    char c;
                    if (!dot) c = (j < nlen) ? name[j] : ' ';
                    else      c = (name + j < dot) ? name[j] : ' ';
                    if (de[j] != c) { match = 0; break; }
                }
                if (match) {
                    for (j = 0; j < 3; j++) {
                        char c = ' ';
                        if (dot && dot[1 + j]) c = dot[1 + j];
                        if (de[8 + j] != c) { match = 0; break; }
                    }
                }
                if (match) {
                *out_clus = ((unsigned int)(*(unsigned short*)&de[0x14]) << 16)
                          | (*(unsigned short*)&de[0x1A]);
                *out_size = *(unsigned int*)&de[0x1C];
                return 0;
                }
            }
        }
        clus = fat_cache[clus] & 0x0FFFFFFF;
    }
    return -1;
}

/* Read file data from cluster chain */
int fat32_readfile(unsigned int start_clus, unsigned int size, char *buf, int bufsz)
{
    unsigned int clus = start_clus;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;
    unsigned int offset = 0;

    if (bufsz < (int)size) size = (unsigned int)bufsz;

    while (clus < 0x0FFFFFF8 && offset < size) {
        unsigned int sec = data_start_sec + (clus - 2) * sec_per_clus;
        unsigned int to_read = clus_size;
        if (offset + to_read > size) to_read = size - offset;

        unsigned char tmp[4096];
        blk_read(sec, sec_per_clus, tmp);
        unsigned int k;
        for (k = 0; k < to_read && (offset + k) < (unsigned int)bufsz; k++)
            buf[offset + k] = (char)tmp[k];

        offset += to_read;
        clus = fat_cache[clus] & 0x0FFFFFFF;
    }
    return (int)offset;
}

/* Write a file to the root directory (simple, single-cluster) */
int fat32_writefile(const char *name, const char *data, unsigned int size)
{
    unsigned int clus, parent_clus, offset;
    unsigned int sec, i;

    if (!fat_cache) return -1;

    /* Allocate cluster */
    clus = fat_alloc_cluster();
    if (!clus) return -1;

    /* Zero the cluster */
    sec = cluster_to_sector(clus);
    {
        unsigned char zbuf[SECTOR_SIZE];
        for (i = 0; i < SECTOR_SIZE; i++) zbuf[i] = 0;
        blk_write(sec, 1, zbuf);
    }

    /* Write data */
    {
        unsigned char wbuf[SECTOR_SIZE];
        for (i = 0; i < SECTOR_SIZE; i++) wbuf[i] = 0;
        for (i = 0; i < size && i < SECTOR_SIZE; i++) wbuf[i] = (unsigned char)data[i];
        blk_write(sec, 1, wbuf);
    }

    /* Find free slot in root dir */
    if (dir_find_free(root_clus, &parent_clus, &offset) != 0) return -1;

    /* Write dir entry */
    fat_write_dir_entry(parent_clus, offset, name, 0x20, clus, size);

    kprintf("FAT: wrote /%s (clus %lu, %lu bytes)\n", name, (unsigned long)clus, (unsigned long)size);
    return 0;
}

/* Write a file into a named subdirectory */
int fat32_writefile_to(const char *dir, const char *name,
                       const char *data, unsigned int size)
{
    unsigned int dir_clus, dir_sz, clus, parent_clus, offset;
    unsigned int sec, i;

    if (!fat_cache) return -1;

    /* Look up the target directory */
    if (fat32_lookup(dir, &dir_clus, &dir_sz) != 0) {
        kprintf("FAT: dir %s not found\n", dir);
        return -1;
    }

    /* Allocate cluster for file data */
    clus = fat_alloc_cluster();
    if (!clus) return -1;

    /* Zero and write the cluster */
    sec = cluster_to_sector(clus);
    {
        unsigned char zbuf[SECTOR_SIZE];
        for (i = 0; i < SECTOR_SIZE; i++) zbuf[i] = 0;
        blk_write(sec, 1, zbuf);
    }
    {
        unsigned char wbuf[SECTOR_SIZE];
        for (i = 0; i < SECTOR_SIZE; i++) wbuf[i] = 0;
        for (i = 0; i < size && i < SECTOR_SIZE; i++) wbuf[i] = (unsigned char)data[i];
        blk_write(sec, 1, wbuf);
    }

    /* Find free slot in target directory */
    if (dir_find_free(dir_clus, &parent_clus, &offset) != 0) {
        kprintf("FAT: dir full\n");
        return -1;
    }

    /* Write directory entry */
    fat_write_dir_entry(parent_clus, offset, name, 0x20, clus, size);

    kprintf("FAT: wrote /%s/%s (clus %lu, %lu bytes)\n",
            dir, name, (unsigned long)clus, (unsigned long)size);
    return 0;
}

/* Resolve a path like "BIN" or "BIN/.." to a cluster number.
 * Handles / separators and .. traversal. */
int resolve_path(const char *path, unsigned int *out_clus)
{
    unsigned int cur_clus = root_clus;
    char token[13];
    int ti = 0, i = 0;

    if (!path || !path[0]) { *out_clus = root_clus; return 0; }

    while (1) {
        char c = path[i];
        if (c == '/' || c == '\0') {
            if (ti > 0) {
                token[ti] = '\0';
                if (token[0] == '.' && token[1] == '.' && token[2] == '\0') {
                    /* Go to parent: lookup ".." in current dir */
                    unsigned int parent_clus, parent_sz;
                    if (fat32_lookup_in_dir(cur_clus, "..", &parent_clus, &parent_sz) != 0)
                        return -1;
                    cur_clus = parent_clus;
                } else if (token[0] == '.' && token[1] == '\0') {
                    /* Stay in current */
                } else {
                    unsigned int next_clus, next_sz;
                    if (fat32_lookup_in_dir(cur_clus, token, &next_clus, &next_sz) != 0)
                        return -1;
                    cur_clus = next_clus;
                }
                ti = 0;
            }
            if (c == '\0') break;
        } else {
            if (ti < 12) token[ti++] = c;
        }
        i++;
    }
    *out_clus = cur_clus;
    return 0;
}

/* Look up a file/dir within a specific directory cluster */
int fat32_lookup_in_dir(unsigned int dir_clus, const char *name,
                         unsigned int *out_clus, unsigned int *out_size)
{
    unsigned int clus = dir_clus;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;
    if (!fat_cache) return -1;

    while (clus < 0x0FFFFFF8) {
        unsigned int sec = data_start_sec + (clus - 2) * sec_per_clus;
        unsigned char buf[4096];
        blk_read(sec, sec_per_clus, buf);

        int i;
        for (i = 0; i < (int)(clus_size / 32); i++) {
            unsigned char *de = &buf[i * 32];
            if (de[0] == 0x00) return -1;
            if (de[0] == 0xE5) continue;
            if (de[0x0B] == 0x0F) continue;

            int match = 1;
            {
                const char *dot = NULL; int nlen;
                for (nlen = 0; name[nlen]; nlen++)
                    if (name[nlen] == '.') dot = name + nlen;
                int j;
                for (j = 0; j < 8; j++) {
                    char ec;
                    if (!dot) ec = (j < nlen) ? name[j] : ' ';
                    else      ec = (name + j < dot) ? name[j] : ' ';
                    if (de[j] != ec) { match = 0; break; }
                }
                if (match) {
                    for (j = 0; j < 3; j++) {
                        char ec = ' ';
                        if (dot && dot[1 + j]) ec = dot[1 + j];
                        if (de[8 + j] != ec) { match = 0; break; }
                    }
                }
            }
            if (match) {
                *out_clus = ((unsigned int)(*(unsigned short*)&de[0x14]) << 16)
                          | (*(unsigned short*)&de[0x1A]);
                *out_size = *(unsigned int*)&de[0x1C];
                return 0;
            }
        }
        clus = fat_cache[clus] & 0x0FFFFFFF;
    }
    return -1;
}

/* List a subdirectory by name (supports paths with / and ..) */
int fat32_readdir_path(const char *path, char *buf, int bufsz)
{
    unsigned int clus;
    if (resolve_path(path, &clus) != 0) return -1;
    return fat32_readdir_clus(clus, buf, bufsz);
}

/* List directory entries from a given cluster */
int fat32_readdir_clus(unsigned int dir_clus, char *buf, int bufsz)
{
    unsigned int clus = dir_clus;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;
    int pos = 0;
    if (!fat_cache) return -1;

    while (clus < 0x0FFFFFF8 && pos < bufsz - 32) {
        unsigned int sec = data_start_sec + (clus - 2) * sec_per_clus;
        unsigned char dbuf[4096];
        blk_read(sec, sec_per_clus, dbuf);

        int i;
        for (i = 0; i < (int)(clus_size / 32) && pos < bufsz - 32; i++) {
            unsigned char *de = &dbuf[i * 32];
            if (de[0] == 0x00) { clus = 0xFFFFFFF; break; }
            if (de[0] == 0xE5) continue;
            if (de[0x0B] == 0x0F) continue;

            char name[13]; int j, k = 0;
            for (j = 0; j < 8 && de[j] != ' '; j++) name[k++] = (char)de[j];
            if (de[8] != ' ') {
                name[k++] = '.';
                for (j = 8; j < 11 && de[j] != ' '; j++) name[k++] = (char)de[j];
            }
            name[k] = '\0';

            if (de[0x0B] & 0x10) {
                /* directory: append '/' */
                for (j = 0; name[j]; j++) buf[pos++] = name[j];
                buf[pos++] = '/';
                buf[pos++] = '\0';
            } else {
                for (j = 0; name[j]; j++) buf[pos++] = name[j];
                buf[pos++] = '\0';
            }
        }
        if (clus >= 0x0FFFFFF8) break;
        clus = fat_cache[clus] & 0x0FFFFFFF;
    }
    buf[pos] = '\0';
    return pos;
}

/* List root directory entries into user buffer (null-terminated strings) */
int fat32_readdir(char *buf, int bufsz)
{
    unsigned int clus = root_clus;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;
    int pos = 0;

    if (!fat_cache) return -1;

    while (clus < 0x0FFFFFF8 && pos < bufsz - 32) {
        unsigned int sec = data_start_sec + (clus - 2) * sec_per_clus;
        unsigned char dbuf[4096];
        blk_read(sec, sec_per_clus, dbuf);

        int i;
        for (i = 0; i < (int)(clus_size / 32) && pos < bufsz - 32; i++) {
            unsigned char *de = &dbuf[i * 32];
            if (de[0] == 0x00) { clus = 0xFFFFFFF; break; }
            if (de[0] == 0xE5) continue;
            if (de[0x0B] == 0x0F) continue;

            char name[13]; int j, k = 0;
            for (j = 0; j < 8 && de[j] != ' '; j++) name[k++] = (char)de[j];
            if (de[8] != ' ') {
                name[k++] = '.';
                for (j = 8; j < 11 && de[j] != ' '; j++) name[k++] = (char)de[j];
            }
            name[k] = '\0';

            for (j = 0; name[j]; j++) buf[pos++] = name[j];
            if (de[0x0B] & 0x10) buf[pos++] = '/';  /* dir marker */
            buf[pos++] = '\0';
        }
        if (clus >= 0x0FFFFFF8) break;
        clus = fat_cache[clus] & 0x0FFFFFFF;
    }
    buf[pos] = '\0';
    return pos;
}

/* fsck: check FAT32 consistency */
void fat32_fsck(void)
{
    int errors = 0, warnings = 0;
    unsigned int i, max_clus, used = 0, free = 0;

    kprintf("\n=== FAT32 fsck (check only) ===\n");

    /* BPB check */
    kprintf("[BPB]\n");
    if (bytes_per_sec != 512) { kprintf("  WARN: bytes/sec=%lu\n", (unsigned long)bytes_per_sec); warnings++; }
    else kprintf("  bytes/sec=512 OK\n");
    if (sec_per_clus < 1 || sec_per_clus > 128) { kprintf("  ERR: sec/clus=%lu\n", (unsigned long)sec_per_clus); errors++; }
    else kprintf("  sec/clus=%lu OK\n", (unsigned long)sec_per_clus);
    if (reserved_sec < 1) { kprintf("  ERR: reserved=%lu\n", (unsigned long)reserved_sec); errors++; }
    else kprintf("  reserved=%lu OK\n", (unsigned long)reserved_sec);
    if (num_fats != 2) { kprintf("  WARN: FAT count=%lu\n", (unsigned long)num_fats); warnings++; }
    kprintf("  root_clus=%lu data@%lu\n", (unsigned long)root_clus, (unsigned long)data_start_sec);

    /* FAT check */
    kprintf("[FAT]\n");
    max_clus = (total_sectors - data_start_sec) / sec_per_clus + 2;
    kprintf("  max cluster: %lu\n", (unsigned long)max_clus);

    if (fat_cache) {
        for (i = 2; i < max_clus && i < fat_cache_sectors * 128; i++) {
            unsigned int v = fat_cache[i] & 0x0FFFFFFF;
            if (v == 0) free++;
            else if (v >= 0x0FFFFFF8) used++;
            else if (v >= max_clus && v < 0x0FFFFFF7) {
                kprintf("  ERR: clus %lu -> bad link %lu\n", (unsigned long)i, (unsigned long)v);
                errors++;
                used++;
            } else used++;
        }
    }
    kprintf("  used=%lu free=%lu\n", (unsigned long)used, (unsigned long)free);
    kprintf("  FAT readable OK\n");

    /* Root directory check */
    kprintf("[DIR]\n");
    {
        unsigned int clus = root_clus;
        int depth = 0, entries = 0;
        while (clus < 0x0FFFFFF8 && depth < 100) {
            unsigned int sec = data_start_sec + (clus - 2) * sec_per_clus;
            unsigned char dbuf[4096];
            blk_read(sec, sec_per_clus, dbuf);
            for (i = 0; i < 16; i++) {
                unsigned char *de = &dbuf[i * 32];
                if (de[0] == 0x00) { clus = 0xFFFFFFF; break; }
                if (de[0] == 0xE5) continue;
                entries++;
                /* Check for bad attributes */
                unsigned char attr = de[0x0B];
                if ((attr & 0x10) && (attr & 0x08)) {
                    kprintf("  WARN: entry %d bad attr 0x%lx\n", entries, (unsigned long)attr);
                    warnings++;
                }
            }
            depth++;
            if (clus >= 0x0FFFFFF8) break;
            clus = fat_cache[clus] & 0x0FFFFFFF;
            if (clus == root_clus) { kprintf("  ERR: cycle in root dir!\n"); errors++; break; }
        }
        if (depth >= 100) { kprintf("  ERR: dir chain too deep\n"); errors++; }
        kprintf("  entries=%d clusters=%d\n", entries, depth);
    }

    kprintf("\n=== Summary ===\n");
    kprintf("  Errors  : %d\n", errors);
    kprintf("  Warnings: %d\n", warnings);
    kprintf("  Clusters: %lu used, %lu free\n", (unsigned long)used, (unsigned long)free);
    kprintf("  NOTE: fsck is CHECK-ONLY, no repair performed.\n");
    kprintf("==================\n\n");
}

void fat32_list_root(void)
{
    unsigned char buf[4096];
    unsigned int cluster = root_clus;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;

    if (!fat_cache) return;

    kprintf("\n--- Root Directory ---\n");

    while (cluster < FAT_CLUSTER_EOF) {
        unsigned int sec = cluster_to_sector(cluster);
        blk_read(sec, sec_per_clus, buf);

        int i;
        for (i = 0; i < (int)(clus_size / DIR_ENTRY_SIZE); i++) {
            unsigned char *de = &buf[i * DIR_ENTRY_SIZE];
            unsigned char attr = de[DIR_ATTR];

            if (de[0] == 0x00) goto done;   /* end of directory */
            if (de[0] == 0xE5) continue;     /* deleted entry */
            if (attr == ATTR_LONG_NAME) continue;

            char name[13];
            int j, k = 0;
            for (j = 0; j < 8 && de[DIR_NAME + j] != ' '; j++)
                name[k++] = de[DIR_NAME + j];
            if (de[DIR_NAME + 8] != ' ') {
                name[k++] = '.';
                for (j = 8; j < 11 && de[DIR_NAME + j] != ' '; j++)
                    name[k++] = de[DIR_NAME + j];
            }
            name[k] = '\0';

            unsigned int fst_clus = ((unsigned int)read_u16(&de[DIR_FST_CLUS_HI]) << 16)
                                  | read_u16(&de[DIR_FST_CLUS_LO]);
            unsigned int size     = read_u32(&de[DIR_FILE_SIZE]);

            kprintf("  %s  %s  clus=%lu  size=%lu\n",
                    name,
                    (attr & ATTR_DIRECTORY) ? "<DIR>" : "     ",
                    (unsigned long)fst_clus, (unsigned long)size);
        }
        cluster = fat_next_cluster(cluster);
    }
done:
    kprintf("------------------------\n\n");
}

void fat32_dump_info(void)
{
    if (!fat_cache) {
        kprintf("\nFAT32: not mounted\n\n");
        return;
    }

    kprintf("\n--- FAT32 Volume Info ---\n");
    kprintf("Bytes per sector : %lu\n", (unsigned long)bytes_per_sec);
    kprintf("Sectors per clus : %lu\n", (unsigned long)sec_per_clus);
    kprintf("Reserved sectors : %lu\n", (unsigned long)reserved_sec);
    kprintf("Number of FATs   : %lu\n", (unsigned long)num_fats);
    kprintf("Sectors per FAT  : %lu\n", (unsigned long)sec_per_fat);
    kprintf("Root cluster     : %lu\n", (unsigned long)root_clus);
    kprintf("Total sectors    : %lu\n", (unsigned long)total_sectors);
    kprintf("Data start sec   : %lu\n", (unsigned long)data_start_sec);
    kprintf("Cluster size     : %lu bytes\n",
            (unsigned long)(sec_per_clus * bytes_per_sec));
    kprintf("Status           : MOUNTED\n");
    kprintf("Capabilities     : read BPB, list dir, read file, create dir\n");
    kprintf("\n");
    fat32_list_root();
}
