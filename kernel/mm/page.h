/*
 * MyVibeOS Physical Page Allocator
 *
 * A simple bitmap-based allocator that manages physical pages
 * starting from _kernel_end up to the RAM limit discovered via DTB.
 *
 * Page size: 4096 bytes.
 * Allocation is O(n) linear scan; suitable for teaching purposes.
 * No buddy algorithm, no NUMA awareness, single region only.
 */

#ifndef _PAGE_H
#define _PAGE_H

#define PAGE_SIZE  4096
#define PAGE_SHIFT 12
#define PAGE_MASK  (PAGE_SIZE - 1)
#define PAGE_ALIGN(addr)  (((unsigned long)(addr) + PAGE_MASK) & ~PAGE_MASK)
#define PAGE_ALIGN_UP(addr)  PAGE_ALIGN((unsigned long)(addr) + PAGE_MASK)

/* Allocate a single zero-filled physical page.  Returns physical address, or 0 on OOM. */
void *alloc_page(void);

/* Free a previously allocated page.  addr must be the value returned by alloc_page(). */
void  free_page(void *addr);

/* Initialize the page allocator over [ram_base, ram_base + ram_size). */
void  page_init(unsigned long ram_base, unsigned long ram_size);

/* Query allocator state (for raminfo). */
unsigned long page_get_total(void);
unsigned long page_get_free(void);
unsigned long page_get_region_start(void);
unsigned long page_get_region_end(void);
unsigned long page_get_kernel_start(void);
unsigned long page_get_kernel_end(void);
unsigned long page_get_ram_base(void);
unsigned long page_get_ram_size(void);

#endif /* _PAGE_H */
