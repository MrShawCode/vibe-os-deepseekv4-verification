/*
 * MyVibeOS Physical Page Allocator Implementation
 *
 * Bitmap-based, single region, linear-scan allocation.
 * The bitmap is stored at the beginning of the managed region.
 */

#include "page.h"
#include "../log.h"
#include "../debug.h"

/* Linker-defined symbols */
extern unsigned long _kernel_start;
extern unsigned long _kernel_end;

/* Internal state */
static struct {
    unsigned long ram_base;
    unsigned long ram_size;
    unsigned long region_start;   /* first managed byte */
    unsigned long region_end;     /* RAM end */
    unsigned long first_page;     /* first allocatable page address */
    unsigned long total_pages;
    unsigned long free_count;
    unsigned char *bitmap;
} pa;

/* --- Bitmap helpers --- */

static inline void bm_set(int idx)
{
    pa.bitmap[idx / 8] |= (unsigned char)(1 << (idx % 8));
}

static inline void bm_clear(int idx)
{
    pa.bitmap[idx / 8] &= (unsigned char)~(1 << (idx % 8));
}

static inline int bm_test(int idx)
{
    return (pa.bitmap[idx / 8] >> (idx % 8)) & 1;
}

/* --- Public API --- */

void page_init(unsigned long ram_base, unsigned long ram_size)
{
    unsigned long kernel_start = (unsigned long)&_kernel_start;
    unsigned long kernel_end   = (unsigned long)&_kernel_end;
    unsigned long bitmap_bytes;
    unsigned long bitmap_pages;
    unsigned long i;

    pa.ram_base      = ram_base;
    pa.ram_size      = ram_size;
    pa.region_start  = PAGE_ALIGN_UP(kernel_end);
    pa.region_end    = ram_base + ram_size;

    /* Sanity check */
    if (pa.region_start >= pa.region_end) {
        kprintf("  page_init: no memory available for page allocator!\n");
        pa.total_pages = 0;
        pa.free_count  = 0;
        return;
    }

    /* Calculate total pages that could fit in the region */
    pa.total_pages = (pa.region_end - pa.region_start) / PAGE_SIZE;

    /* Bitmap size: 1 bit per page, rounded up to bytes */
    bitmap_bytes = (pa.total_pages + 7) / 8;
    bitmap_pages = (bitmap_bytes + PAGE_SIZE - 1) / PAGE_SIZE;

    /* Place bitmap at the start of the managed region */
    pa.bitmap = (unsigned char *)pa.region_start;

    /* First allocatable page is after the bitmap */
    pa.first_page = pa.region_start + bitmap_pages * PAGE_SIZE;

    /* Recalculate: only pages after the bitmap are allocatable */
    pa.total_pages = (pa.region_end - pa.first_page) / PAGE_SIZE;
    pa.free_count  = pa.total_pages;

    /* Clear the bitmap (all pages free) */
    for (i = 0; i < bitmap_bytes; i++) {
        pa.bitmap[i] = 0;
    }

    /* Mark the pages occupied by the bitmap itself as used */
    for (i = 0; i < bitmap_pages && i < pa.total_pages; i++) {
        bm_set((int)i);
        pa.free_count--;
    }

    kprintf("  Page allocator initialized\n");
    kprintf("    Kernel      : 0x%lx - 0x%lx\n", kernel_start, kernel_end);
    kprintf("    Managed     : 0x%lx - 0x%lx\n", pa.first_page, pa.region_end);
    kprintf("    Total pages : %lu (%lu KB)\n",
            pa.total_pages, pa.total_pages * PAGE_SIZE / 1024);
    kprintf("    Free pages  : %lu\n", pa.free_count);
}

void *alloc_page(void)
{
    unsigned long i;

    for (i = 0; i < pa.total_pages; i++) {
        if (!bm_test((int)i)) {
            bm_set((int)i);
            pa.free_count--;
            return (void *)(pa.first_page + i * PAGE_SIZE);
        }
    }

    kprintf("[page] Out of memory! (%lu pages exhausted)\n", pa.total_pages);
    return (void *)0;
}

void free_page(void *addr)
{
    unsigned long a = (unsigned long)addr;

    if (a < pa.first_page || a >= pa.region_end) {
        kprintf("[page] free_page: invalid address 0x%lx\n", a);
        return;
    }

    if (a & PAGE_MASK) {
        kprintf("[page] free_page: unaligned address 0x%lx\n", a);
        return;
    }

    unsigned long idx = (a - pa.first_page) / PAGE_SIZE;

    if (idx >= pa.total_pages) {
        kprintf("[page] free_page: index out of range (%lu >= %lu)\n",
                idx, pa.total_pages);
        return;
    }

    if (!bm_test((int)idx)) {
        kprintf("[page] free_page: double-free at 0x%lx\n", a);
        return;
    }

    bm_clear((int)idx);
    pa.free_count++;
}

/* --- Query functions --- */

unsigned long page_get_total(void)         { return pa.total_pages; }
unsigned long page_get_free(void)          { return pa.free_count; }
unsigned long page_get_region_start(void)  { return pa.first_page; }
unsigned long page_get_region_end(void)    { return pa.region_end; }
unsigned long page_get_kernel_start(void)  { return (unsigned long)&_kernel_start; }
unsigned long page_get_kernel_end(void)    { return (unsigned long)&_kernel_end; }
unsigned long page_get_ram_base(void)      { return pa.ram_base; }
unsigned long page_get_ram_size(void)      { return pa.ram_size; }
