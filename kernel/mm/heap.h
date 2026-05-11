/*
 * MyVibeOS Kernel Heap
 *
 * Fine-grained dynamic memory allocator (kmalloc / kfree)
 * built on top of the page allocator and Sv39 paging.
 *
 * The heap lives in a dedicated high VA region:
 *   HEAP_VA_START = 0xFFFFFFC0_0000_0000
 * Physical pages are mapped on demand via vm_map_page().
 */

#ifndef _HEAP_H
#define _HEAP_H

/* Allocate a block of at least `size` bytes.  Returns a
 * 16-byte-aligned pointer, or NULL on out-of-memory. */
void *kmalloc(unsigned long size);

/* Free a block previously returned by kmalloc(). */
void  kfree(void *ptr);

/* Print heap statistics (pages, allocated/free bytes). */
void  heap_dump_info(void);

#endif /* _HEAP_H */
