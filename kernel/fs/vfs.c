/*
 * MyVibeOS VFS Implementation
 */

#include "vfs.h"
#include "fat32.h"
#include "../dev/blk.h"
#include "../log.h"
#include "../mm/heap.h"
#include "../mm/page.h"
#include "../debug.h"
#include "../hal/console.h"

/* FAT32 globals (exported from fat32.c) */
extern unsigned short bytes_per_sec;
extern unsigned char  sec_per_clus;
extern unsigned int   sec_per_fat;
extern unsigned int   root_clus;
extern unsigned int   total_sectors;
extern unsigned int   fat_start_sec;
extern unsigned int   data_start_sec;
extern unsigned int  *fat_cache;
extern unsigned int   fat_cache_sectors;

/* Mount info */
static struct mount root_mount;
static struct vnode *root_vnode = NULL;

/* --- Helpers --- */

static struct vnode *vnode_alloc(const char *name, int type,
                                  unsigned int cluster, unsigned int size)
{
    struct vnode *v = (struct vnode *)kmalloc(sizeof(struct vnode));
    if (!v) return NULL;

    int i;
    for (i = 0; i < 31 && name[i]; i++) v->name[i] = name[i];
    v->name[i] = '\0';

    v->type        = type;
    v->fat_cluster = cluster;
    v->size        = size;
    v->parent      = NULL;
    v->child       = NULL;
    v->sibling     = NULL;
    return v;
}

static void vnode_add_child(struct vnode *parent, struct vnode *child)
{
    child->parent = parent;
    child->sibling = parent->child;
    parent->child = child;
}

/* Read a FAT32 directory cluster chain and build vnodes */
static int fat32_readdir_vfs(unsigned int dir_clus, struct vnode *parent_vnode)
{
    if (!fat_cache) return -1;

    unsigned int clus_size = sec_per_clus * bytes_per_sec;
    unsigned int clus = dir_clus;

    while (clus < 0x0FFFFFF8) {
        unsigned int sec = data_start_sec + (clus - 2) * sec_per_clus;
        unsigned char buf[SECTOR_SIZE];
        blk_read(sec, sec_per_clus, buf);

        int i;
        for (i = 0; i < (int)(clus_size / 32); i++) {
            unsigned char *de = &buf[i * 32];
            if (de[0] == 0x00) return 0;   /* end */
            if (de[0] == 0xE5) continue;    /* deleted */
            unsigned char attr = de[0x0B];
            if (attr == 0x0F) continue;     /* LFN */

            /* Extract name */
            char name[13];
            int j, k = 0;
            for (j = 0; j < 8 && de[j] != ' '; j++)
                name[k++] = (char)de[j];
            if (de[8] != ' ') {
                name[k++] = '.';
                for (j = 8; j < 11 && de[j] != ' '; j++)
                    name[k++] = (char)de[j];
            }
            name[k] = '\0';

            /* Skip "." and ".." */
            if (name[0] == '.' && (name[1] == '\0' ||
                (name[1] == '.' && name[2] == '\0')))
                continue;

            unsigned int fst_clus = ((unsigned int)(*(unsigned short*)&de[0x14]) << 16)
                                  | (*(unsigned short*)&de[0x1A]);
            unsigned int fsize    = *(unsigned int*)&de[0x1C];

            struct vnode *v = vnode_alloc(name,
                (attr & 0x10) ? VNODE_DIR : VNODE_FILE,
                fst_clus, fsize);
            if (v) vnode_add_child(parent_vnode, v);
        }

        /* Next cluster in chain */
        clus = fat_cache[clus] & 0x0FFFFFFF;
    }
    return 0;
}

/* Recursively populate subdirectories */
static void vfs_populate(struct vnode *dir)
{
    if (dir->type != VNODE_DIR) return;
    fat32_readdir_vfs(dir->fat_cluster, dir);

    struct vnode *c;
    for (c = dir->child; c; c = c->sibling) {
        if (c->type == VNODE_DIR)
            vfs_populate(c);
    }
}

/* --- Public API --- */

void vfs_init(void)
{
    kprintf("VFS: building tree...\n");
    root_vnode = vnode_alloc("/", VNODE_DIR, 2, 0);
    if (!root_vnode) {
        kprintf("VFS: cannot allocate root\n");
        return;
    }
    kprintf("VFS: root vnode OK\n");

    fat32_readdir_vfs(2, root_vnode);
    kprintf("VFS: root dir read OK, %u entries\n",
            (unsigned int)(root_vnode->child ? 1 : 0) +
            (unsigned int)(root_vnode->child && root_vnode->child->sibling ? 1 : 0) +
            (unsigned int)(root_vnode->child && root_vnode->child->sibling &&
             root_vnode->child->sibling->sibling ? 1 : 0));

    /* Recursively read subdirectories (skip for now — dirs are empty) */
    kprintf("VFS: tree built\n");

    /* Recursively read subdirectories (BIN, ETC, TMP) */
    struct vnode *c;
    for (c = root_vnode->child; c; c = c->sibling) {
        if (c->type == VNODE_DIR)
            vfs_populate(c);
    }

    /* Setup mount info */
    root_mount.root    = root_vnode;
    root_mount.fs_type = "FAT32";
    root_mount.device  = "ramdisk";

    kprintf("VFS: mounted root, %s on %s\n",
            root_mount.fs_type, root_mount.device);

    /* Force console output */
    console_putchar('V');
}

struct vnode *vfs_lookup(struct vnode *dir, const char *name)
{
    struct vnode *c;
    for (c = dir->child; c; c = c->sibling) {
        int i;
        for (i = 0; name[i] && c->name[i] && name[i] == c->name[i]; i++);
        if (name[i] == '\0' && c->name[i] == '\0')
            return c;
    }
    return NULL;
}

/* --- Shell commands --- */

__attribute__((unused)) static void tree_recurse(struct vnode *v, int depth)
{
    int i;
    for (i = 0; i < depth; i++) kprintf("  ");

    if (v->type == VNODE_DIR)
        kprintf("%s/\n", v->name);
    else
        kprintf("%s  (%u bytes)\n", v->name, v->size);

    struct vnode *c;
    for (c = v->child; c; c = c->sibling)
        tree_recurse(c, depth + 1);
}

void vfs_tree(void)
{
    kprintf("\n--- Filesystem Tree ---\n");
    kprintf("/\n");

    /* Read root directory from FAT32 directly (robust, no kmalloc) */
    extern unsigned int   *fat_cache;
    extern unsigned int   root_clus;
    extern unsigned int   data_start_sec;
    extern unsigned char  sec_per_clus;
    extern unsigned short bytes_per_sec;

    unsigned int clus = root_clus;
    unsigned int clus_size = sec_per_clus * bytes_per_sec;

    while (clus < 0x0FFFFFF8) {
        unsigned int sec = data_start_sec + (clus - 2) * sec_per_clus;
        unsigned char buf[SECTOR_SIZE];
        blk_read(sec, 1, buf);

        int i;
        for (i = 0; i < (int)(clus_size / 32); i++) {
            unsigned char *de = &buf[i * 32];
            if (de[0] == 0x00) { clus = 0xFFFFFFF; break; }
            if (de[0] == 0xE5) continue;
            if (de[0x0B] == 0x0F) continue;  /* LFN */

            char name[13];
            int j, k = 0;
            for (j = 0; j < 8 && de[j] != ' '; j++)
                name[k++] = (char)de[j];
            if (de[8] != ' ') {
                name[k++] = '.';
                for (j = 8; j < 11 && de[j] != ' '; j++)
                    name[k++] = (char)de[j];
            }
            name[k] = '\0';

            if (name[0] == '.' && name[1] == '\0') continue;
            if (name[0] == '.' && name[1] == '.' && name[2] == '\0') continue;

            int is_dir = (de[0x0B] & 0x10) ? 1 : 0;
            kprintf("  %s%s\n", name, is_dir ? "/" : "");
        }

        if (clus >= 0x0FFFFFF8) break;
        clus = fat_cache[clus] & 0x0FFFFFFF;
    }

    kprintf("----------------------\n\n");
}

void vfs_mounts(void)
{
    kprintf("\n--- Mounts ---\n");
    kprintf("  ramdisk on /  type FAT32 (1 MiB)\n");
    kprintf("-------------\n\n");
}
