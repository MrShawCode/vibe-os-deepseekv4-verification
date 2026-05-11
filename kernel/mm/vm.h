/*
 * MyVibeOS Sv39 Virtual Memory Manager
 *
 * Implements Sv39 3-level page table construction and paging enable.
 * Uses 2 MB mega-pages (PMD-level leaf entries) for identity mapping
 * of physical RAM and MMIO regions.
 *
 * Address space layout (identity-mapped, VA == PA):
 *   - RAM:     0x80000000 - RAM_END   (RWX, 2 MB mega-pages)
 *   - PLIC:    0x0c000000 - 0x0e000000 (RW,  2 MB mega-pages)
 *
 * Reserved for future user space:
 *   - 0x00000000_00000000 - 0x0000003F_FFFFFFFF  (256 GB)
 */

#ifndef _VM_H
#define _VM_H

#include "page.h"

/* --- Sv39 Definitions --- */

typedef unsigned long pte_t;

/* PTE flags (bits 9:0) */
#define PTE_V       (1UL << 0)
#define PTE_R       (1UL << 1)
#define PTE_W       (1UL << 2)
#define PTE_X       (1UL << 3)
#define PTE_U       (1UL << 4)
#define PTE_G       (1UL << 5)
#define PTE_A       (1UL << 6)
#define PTE_D       (1UL << 7)

/* Common combinations */
#define PTE_RWX     (PTE_R | PTE_W | PTE_X)
#define PTE_RW      (PTE_R | PTE_W)
#define PTE_RX      (PTE_R | PTE_X)

/* satp MODE field */
#define SATP_MODE_SV39  (8UL << 60)

/* VA index extraction */
#define PGD_SHIFT  30
#define PMD_SHIFT  21
#define PTE_SHIFT  12

#define PGDX(va)   (((unsigned long)(va) >> PGD_SHIFT) & 0x1FF)
#define PMDX(va)   (((unsigned long)(va) >> PMD_SHIFT) & 0x1FF)
#define PTEX(va)   (((unsigned long)(va) >> PTE_SHIFT) & 0x1FF)

/* Mega-page and page sizes */
#define MEGA_PAGE_SIZE  (1UL << PMD_SHIFT)  /* 2 MB */
#define MEGA_PAGE_MASK  (MEGA_PAGE_SIZE - 1)

/* Convert PA to PTE PPN field (bits 53:10) */
static inline pte_t pa_to_pte(unsigned long pa)
{
    return ((pa >> PAGE_SHIFT) << 10);
}

/* Extract PA from PTE */
static inline unsigned long pte_to_pa(pte_t pte)
{
    return ((pte >> 10) << PAGE_SHIFT);
}

/* --- Public API --- */

/* Build Sv39 page tables and enable paging */
void vm_init(unsigned long ram_end);

/* Print paging status (for 'paging' shell command) */
void vm_dump_info(void);

/*
 * Map a 4 KB physical page into the Sv39 page table.
 * Intermediate page table levels (PMD, PTE) are allocated on demand
 * from the page allocator.
 *
 * Returns 0 on success, -1 on failure (no physical memory).
 */
int vm_map_page(unsigned long va, unsigned long pa, unsigned long flags);

/* Return the kernel PGD pointer (for diagnostics) */
pte_t *get_pgd(void);

/*
 * Save / restore leaf PTEs for a user VA range.
 * Used to protect the current process's mappings across a nested
 * loader_run_elf() call (e.g. shell running a child program).
 */
void vm_save_user_ptes(unsigned long va_start, unsigned long va_end);
void vm_restore_user_ptes(void);

#endif /* _VM_H */
