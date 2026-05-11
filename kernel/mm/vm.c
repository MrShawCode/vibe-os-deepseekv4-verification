/*
 * MyVibeOS Sv39 Page Table Manager
 *
 * Constructs identity-mapped page tables using 2 MB mega-pages
 * and enables paging by writing satp.
 */

#include "vm.h"
#include "../log.h"
#include "../debug.h"

/* Page table roots (physical addresses) */
static pte_t *pgd_pa;       /* PGD physical address */
static pte_t *pmd_ram_pa;   /* PMD for RAM region */
static pte_t *pmd_lo_pa;    /* PMD for low MMIO region */

static unsigned long ram_limit;  /* RAM end (inclusive) */

/* --- Internal: build a PMD-level mega-page entry --- */

static pte_t mega_pte(unsigned long pa, unsigned long flags)
{
    return pa_to_pte(pa) | PTE_V | PTE_A | PTE_D | flags;
}

/* --- Internal: map a 2MB-aligned range using PMD mega-pages --- */

static void map_mega_range(pte_t *pmd, unsigned long va_start,
                           unsigned long va_end, unsigned long flags)
{
    unsigned long va;

    for (va = va_start; va < va_end; va += MEGA_PAGE_SIZE) {
        unsigned int idx = PMDX(va);
        pmd[idx] = mega_pte(va, flags);  /* identity map: VA == PA */
    }
}

/* --- Public API --- */

void vm_init(unsigned long ram_end_in)
{
    unsigned long ram_base;

    ram_limit = ram_end_in;

    kprintf("Building Sv39 page tables...\n");

    /* Allocate PGD (L2, 4 KB, 512 entries) */
    pgd_pa = (pte_t *)alloc_page();
    if (pgd_pa == (void *)0) {
        panic("vm_init: cannot allocate PGD");
    }
    /* Clear PGD */
    for (int i = 0; i < 512; i++) pgd_pa[i] = 0;

    /* Allocate PMD for low MMIO (VGAs 0x0 - 0x3FFFFFFF) */
    pmd_lo_pa = (pte_t *)alloc_page();
    if (pmd_lo_pa == (void *)0) {
        panic("vm_init: cannot allocate PMD for MMIO");
    }
    for (int i = 0; i < 512; i++) pmd_lo_pa[i] = 0;

    /* Allocate PMD for RAM (VGAs 0x80000000 - ) */
    pmd_ram_pa = (pte_t *)alloc_page();
    if (pmd_ram_pa == (void *)0) {
        panic("vm_init: cannot allocate PMD for RAM");
    }
    for (int i = 0; i < 512; i++) pmd_ram_pa[i] = 0;

    /* Link PMDs into PGD */
    pgd_pa[PGDX(0x00000000UL)] = pa_to_pte((unsigned long)pmd_lo_pa) | PTE_V;
    pgd_pa[PGDX(0x80000000UL)] = pa_to_pte((unsigned long)pmd_ram_pa) | PTE_V;

    /*
     * Map MMIO regions:
     *   PLIC at 0x0c000000 (2 MB)
     *   virtio MMIO at 0x10000000 (2 MB) — covers virtio-net @ 0x10008000
     */
    kprintf("  Mapping PLIC: 0x0c000000 - 0x0c400000 (RW)\n");
    map_mega_range(pmd_lo_pa, 0x0c000000UL, 0x0c400000UL, PTE_RW);
    kprintf("  Mapping virtio: 0x10000000 - 0x10200000 (RW)\n");
    map_mega_range(pmd_lo_pa, 0x10000000UL, 0x10200000UL, PTE_RW);

    /*
     * Map RAM: identity map from 0x80000000 to ram_end with RWX.
     */
    ram_base = 0x80000000UL;
    kprintf("  Mapping RAM: 0x%lx - 0x%lx (RWX)\n", ram_base, ram_limit);
    map_mega_range(pmd_ram_pa, ram_base, ram_limit, PTE_RWX);

    kprintf("  PGD @ 0x%lx, PMD_lo @ 0x%lx, PMD_ram @ 0x%lx\n",
            (unsigned long)pgd_pa, (unsigned long)pmd_lo_pa,
            (unsigned long)pmd_ram_pa);

    /* --- Enable paging --- */
    unsigned long satp_val = SATP_MODE_SV39 |
                             (((unsigned long)pgd_pa >> PAGE_SHIFT) & 0xFFFFFFFFFFFUL);
    kprintf("  Enabling paging: satp = 0x%lx\n", satp_val);

    __asm__ volatile ("csrw satp, %0" :: "r"(satp_val));
    __asm__ volatile ("sfence.vma" ::: "memory");

    kprintf("  Sv39 paging is now ACTIVE.\n");
}

/*
 * vm_map_page: map a single 4 KB page into the Sv39 table.
 *
 * Allocates intermediate PMD / PTE tables on demand.
 * Uses the global pgd_pa as root.
 * After writing the PTE, flushes the TLB for the given VA.
 */
int vm_map_page(unsigned long va, unsigned long pa, unsigned long flags)
{
    unsigned int   pgd_idx = PGDX(va);
    unsigned int   pmd_idx = PMDX(va);
    unsigned int   pte_idx = PTEX(va);
    pte_t         *pmd;
    pte_t         *pte_table;

    /* Propagate U bit to intermediate levels for user-accessible pages */
    unsigned long mid_flags = (flags & PTE_U);

    /* --- PGD → PMD --- */
    if (!(pgd_pa[pgd_idx] & PTE_V)) {
        pmd = (pte_t *)alloc_page();
        if (pmd == (void *)0) return -1;
        for (int i = 0; i < 512; i++) pmd[i] = 0;
        pgd_pa[pgd_idx] = pa_to_pte((unsigned long)pmd) | PTE_V | mid_flags;
    } else {
        /* Ensure the PGD entry also carries the U bit if needed */
        if (mid_flags && !(pgd_pa[pgd_idx] & PTE_U)) {
            pgd_pa[pgd_idx] |= PTE_U;
        }
        pmd = (pte_t *)pte_to_pa(pgd_pa[pgd_idx]);
    }

    /* --- PMD → PTE table --- */
    if (pmd[pmd_idx] & PTE_V) {
        if (mid_flags && !(pmd[pmd_idx] & PTE_U)) {
            pmd[pmd_idx] |= PTE_U;
        }
        pte_table = (pte_t *)pte_to_pa(pmd[pmd_idx]);
    } else {
        pte_table = (pte_t *)alloc_page();
        if (pte_table == (void *)0) return -1;
        for (int i = 0; i < 512; i++) pte_table[i] = 0;
        pmd[pmd_idx] = pa_to_pte((unsigned long)pte_table) | PTE_V | mid_flags;
    }

    /* --- PTE → physical page --- */
    pte_table[pte_idx] = pa_to_pte(pa) | PTE_V | PTE_A | PTE_D | flags;

    /* Flush TLB for this virtual address */
    __asm__ volatile ("sfence.vma %0, zero" :: "r"(va) : "memory");

    return 0;
}

void vm_dump_info(void)
{
    unsigned long satp_val;
    __asm__ volatile ("csrr %0, satp" : "=r"(satp_val));

    unsigned long mode = satp_val >> 60;
    const char *mode_str = "Unknown";
    if (mode == 0) mode_str = "Bare (no paging)";
    if (mode == 8) mode_str = "Sv39";

    kprintf("\n--- Paging Status ---\n");
    kprintf("satp           : 0x%lx\n", satp_val);
    kprintf("Mode           : %s (%ld)\n", mode_str, mode);
    kprintf("PGD physical   : 0x%lx\n", (unsigned long)pgd_pa);

    kprintf("\nAddress Translation: Sv39 (3-level, 4 KB pages / 2 MB mega-pages)\n");

    kprintf("\nKernel identity map:\n");
    kprintf("  RAM           : 0x80000000 - 0x%lx (%lu MB, 2 MB mega-pages, RWX)\n",
            ram_limit, (ram_limit - 0x80000000UL) / (1024 * 1024));
    kprintf("  PLIC (MMIO)   : 0x0c000000 - 0x0c400000 (2 x 2 MB mega-pages, RW)\n");

    kprintf("\nReserved virtual address ranges:\n");
    kprintf("  User space    : 0x0000000000000000 - 0x0000003FFFFFFFFF (256 GB)\n");
    kprintf("  Future kernel : 0xFFFFFFC000000000 - 0xFFFFFFFFFFFFFFFF (256 GB)\n");

    kprintf("\nPaging status  : %s\n", (mode == 8) ? "ENABLED" : "DISABLED");
    kprintf("----------------------\n\n");
}

pte_t *get_pgd(void)
{
    return pgd_pa;
}

/*
 * Save leaf PTEs in a user VA range so they can be restored after
 * a nested loader_run_elf() overwrites them.
 */
#define MAX_SAVED_PTES 128
static pte_t saved_ptes[MAX_SAVED_PTES];
static unsigned long saved_vas[MAX_SAVED_PTES];
static int saved_count;

void vm_save_user_ptes(unsigned long va_start, unsigned long va_end)
{
    saved_count = 0;
    for (unsigned long va = va_start; va < va_end; va += PAGE_SIZE) {
        if (saved_count >= MAX_SAVED_PTES) break;

        unsigned int pgd_idx = PGDX(va);
        unsigned int pmd_idx = PMDX(va);
        unsigned int pte_idx = PTEX(va);

        if (!(pgd_pa[pgd_idx] & PTE_V)) continue;

        pte_t *pmd = (pte_t *)pte_to_pa(pgd_pa[pgd_idx]);
        if (!(pmd[pmd_idx] & PTE_V)) continue;

        /* Skip if PMD entry is a mega-page leaf (has R/W/X) */
        if (pmd[pmd_idx] & (PTE_R | PTE_W | PTE_X)) continue;

        pte_t *pte_table = (pte_t *)pte_to_pa(pmd[pmd_idx]);
        if (pte_table[pte_idx] & PTE_V) {
            saved_vas[saved_count] = va;
            saved_ptes[saved_count] = pte_table[pte_idx];
            saved_count++;
        }
    }
}

void vm_restore_user_ptes(void)
{
    for (int i = 0; i < saved_count; i++) {
        unsigned long va = saved_vas[i];

        unsigned int pgd_idx = PGDX(va);
        unsigned int pmd_idx = PMDX(va);
        unsigned int pte_idx = PTEX(va);

        if (!(pgd_pa[pgd_idx] & PTE_V)) continue;

        pte_t *pmd = (pte_t *)pte_to_pa(pgd_pa[pgd_idx]);
        if (!(pmd[pmd_idx] & PTE_V)) continue;
        if (pmd[pmd_idx] & (PTE_R | PTE_W | PTE_X)) continue;

        pte_t *pte_table = (pte_t *)pte_to_pa(pmd[pmd_idx]);
        pte_table[pte_idx] = saved_ptes[i];
        __asm__ volatile("sfence.vma %0, zero" :: "r"(va) : "memory");
    }
}
