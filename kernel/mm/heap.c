/*
 * MyVibeOS Kernel Heap Implementation
 *
 * Uses first-fit allocation within a linked list of heap pages.
 * New 4 KB physical pages are mapped into the dedicated heap VA
 * region on demand.
 */

#include "heap.h"
#include "vm.h"
#include "../log.h"
#include "../debug.h"

/* --- Constants --- */

#define HEAP_VA_START   0xFFFFFFC000000000UL
#define HEAP_VA_END     0xFFFFFFC010000000UL  /* 256 MB window */

#define BLOCK_ALIGN     16
#define BLOCK_HDR_SIZE  sizeof(heap_block_t)
#define MIN_BLOCK_SIZE  (BLOCK_HDR_SIZE + BLOCK_ALIGN)

#define HEAP_MAGIC      0x48454150UL  /* "HEAP" */

/* Per-page overhead: page struct at start of each heap page */
#define PAGE_HDR_SIZE   32

/* --- Block Header --- */

typedef struct heap_block {
    unsigned long size;           /* total block size (header + data) */
    struct heap_block *prev_free; /* previous free block in list */
    struct heap_block *next_free; /* next free block in list */
    unsigned long magic;          /* HEAP_MAGIC for sanity check */
    int  free;                    /* 1 = free, 0 = in use */
} heap_block_t;

/* --- Heap Page --- */

typedef struct heap_page {
    void              *va;        /* virtual address of this page */
    struct heap_page  *next;      /* next heap page in list */
    unsigned long      free_bytes; /* bytes free in this page */
} heap_page_t;

/* --- Global State --- */

static heap_page_t *page_list = NULL;       /* linked list of heap pages */
static unsigned long heap_va_next = HEAP_VA_START;
static unsigned long heap_alloc_total = 0;   /* total allocated user bytes */
static unsigned long heap_free_total = 0;    /* total free bytes across all pages */
static int          heap_page_count = 0;

/* --- Helpers --- */

/* Align `n` up to a multiple of `align` */
static inline unsigned long align_up(unsigned long n, unsigned long align)
{
    return (n + align - 1) & ~(align - 1);
}

/* --- Extend the heap by one 4 KB page --- */

static int heap_extend(void)
{
    void *phys;
    int   rc;

    if (heap_va_next >= HEAP_VA_END) {
        kprintf("[heap] VA space exhausted at 0x%lx\n", heap_va_next);
        return -1;
    }

    /* Allocate physical page */
    phys = alloc_page();
    if (phys == (void *)0) {
        kprintf("[heap] alloc_page() failed\n");
        return -1;
    }

    /* Map it into the heap VA region */
    rc = vm_map_page(heap_va_next, (unsigned long)phys, PTE_RW);
    if (rc != 0) {
        kprintf("[heap] vm_map_page() failed for 0x%lx -> 0x%lx\n",
                heap_va_next, (unsigned long)phys);
        free_page(phys);
        return -1;
    }

    /* Set up the page header at the start of the VA page */
    heap_page_t *pg = (heap_page_t *)heap_va_next;
    pg->va         = (void *)heap_va_next;
    pg->next       = page_list;
    pg->free_bytes = PAGE_SIZE - PAGE_HDR_SIZE;
    page_list      = pg;
    heap_page_count++;

    /* Create initial free block covering the rest of the page */
    heap_block_t *blk = (heap_block_t *)(heap_va_next + PAGE_HDR_SIZE);
    blk->size      = PAGE_SIZE - PAGE_HDR_SIZE;
    blk->prev_free = NULL;
    blk->next_free = NULL;
    blk->magic     = HEAP_MAGIC;
    blk->free      = 1;

    heap_free_total += blk->size;
    heap_va_next    += PAGE_SIZE;

    return 0;
}

/* --- Public API --- */

void *kmalloc(unsigned long size)
{
    unsigned long need;

    if (size == 0) return (void *)0;

    /* Round up to header + aligned user data */
    need = BLOCK_HDR_SIZE + align_up(size, BLOCK_ALIGN);

    /* Walk all heap pages, first-fit */
    heap_page_t *pg = page_list;
    while (pg) {
        unsigned long offset = PAGE_HDR_SIZE;
        while (offset < PAGE_SIZE) {
            heap_block_t *blk = (heap_block_t *)((unsigned long)pg->va + offset);

            if (blk->magic != HEAP_MAGIC) {
                kprintf("[heap] corrupt block at 0x%lx\n",
                        (unsigned long)blk);
                return (void *)0;
            }

            if (blk->free && blk->size >= need) {
                /* Split if remainder is large enough */
                unsigned long remain = blk->size - need;
                if (remain >= MIN_BLOCK_SIZE) {
                    heap_block_t *newb = (heap_block_t *)(
                        (unsigned long)blk + need);
                    newb->size      = remain;
                    newb->prev_free = blk->prev_free;
                    newb->next_free = blk->next_free;
                    newb->magic     = HEAP_MAGIC;
                    newb->free      = 1;

                    /* Update neighbours */
                    if (newb->next_free)
                        newb->next_free->prev_free = newb;
                    if (newb->prev_free)
                        newb->prev_free->next_free = newb;

                    blk->size = need;
                }

                blk->free  = 0;
                blk->magic = HEAP_MAGIC;

                pg->free_bytes    -= blk->size;
                heap_free_total   -= blk->size;
                heap_alloc_total  += (blk->size - BLOCK_HDR_SIZE);

                return (void *)((unsigned long)blk + BLOCK_HDR_SIZE);
            }

            offset += blk->size;
        }
        pg = pg->next;
    }

    /* No suitable block found — extend the heap */
    if (heap_extend() != 0)
        return (void *)0;

    /* Try again exactly once */
    return kmalloc(size);
}

void kfree(void *ptr)
{
    if (ptr == (void *)0) return;

    heap_block_t *blk = (heap_block_t *)((unsigned long)ptr - BLOCK_HDR_SIZE);

    if (blk->magic != HEAP_MAGIC) {
        kprintf("[heap] kfree: bad magic at 0x%lx\n", (unsigned long)ptr);
        return;
    }
    if (blk->free) {
        kprintf("[heap] kfree: double free at 0x%lx\n", (unsigned long)ptr);
        return;
    }

    blk->free = 1;
    heap_alloc_total -= (blk->size - BLOCK_HDR_SIZE);
    heap_free_total  += blk->size;

    /* Find which page this block belongs to */
    heap_page_t *pg = page_list;
    while (pg) {
        unsigned long pstart = (unsigned long)pg->va;
        unsigned long pend   = pstart + PAGE_SIZE;
        unsigned long ba     = (unsigned long)blk;
        if (ba >= pstart && ba < pend) {
            pg->free_bytes += blk->size;
            break;
        }
        pg = pg->next;
    }

    /* Coalesce with next block if free */
    unsigned long next_off = (unsigned long)blk + blk->size;
    if (pg && next_off < (unsigned long)pg->va + PAGE_SIZE) {
        heap_block_t *nextb = (heap_block_t *)next_off;
        if (nextb->magic == HEAP_MAGIC && nextb->free) {
            /* Merge nextb into blk */
            blk->size += nextb->size;
            blk->next_free = nextb->next_free;
            if (nextb->next_free)
                nextb->next_free->prev_free = blk;
            /* Zero out the absorbed header */
            nextb->magic = 0;
        }
    }
}

void heap_dump_info(void)
{
    unsigned long total_bytes = (unsigned long)heap_page_count * (PAGE_SIZE - PAGE_HDR_SIZE);

    kprintf("\n--- Kernel Heap Info ---\n");
    kprintf("Heap VA range  : 0x%lx - 0x%lx\n", HEAP_VA_START, heap_va_next);
    kprintf("Total pages    : %d (%lu KB raw)\n",
            heap_page_count, heap_page_count * PAGE_SIZE / 1024);
    kprintf("Usable space   : %lu bytes (%lu KB)\n",
            total_bytes, total_bytes / 1024);
    kprintf("In use         : %lu bytes\n", heap_alloc_total);
    kprintf("Free           : %lu bytes\n", heap_free_total);
    kprintf("----------------------------\n\n");
}

/* --- Internal init: called once before first use --- */
void heap_init(void)
{
    page_list       = NULL;
    heap_va_next    = HEAP_VA_START;
    heap_alloc_total = 0;
    heap_free_total = 0;
    heap_page_count = 0;
    /* First extension happens on first kmalloc() */
}
