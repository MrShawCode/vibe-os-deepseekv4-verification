/*
 * MyVibeOS Minimal VFS
 */

#ifndef _VFS_H
#define _VFS_H

/* vnode types */
#define VNODE_FILE      0
#define VNODE_DIR       1

/* vnode: represents a file or directory in the VFS tree */
struct vnode {
    char name[32];
    int  type;          /* VNODE_FILE or VNODE_DIR */
    unsigned int size;
    unsigned int fat_cluster;   /* FAT32 first cluster */

    struct vnode *parent;
    struct vnode *child;        /* first child */
    struct vnode *sibling;      /* next sibling */
};

/* Filesystem mount entry */
struct mount {
    struct vnode *root;
    const char   *fs_type;
    const char   *device;
};

/* --- API --- */

/* Build VFS tree from FAT32 */
void vfs_init(void);

/* Look up a child by name */
struct vnode *vfs_lookup(struct vnode *dir, const char *name);

/* --- Commands --- */
void vfs_mounts(void);
void vfs_tree(void);

#endif /* _VFS_H */
