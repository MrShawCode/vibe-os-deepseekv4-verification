/*
 * MyVibeOS User Program Loader
 *
 * Loads ELF from embedded binary or FAT32 filesystem.
 */

#include "loader.h"
#include "proc.h"
#include "sched.h"
#include "timerq.h"
#include "sem.h"
#include "../mm/heap.h"
#include "../mm/page.h"
#include "../mm/vm.h"
#include "../log.h"
#include "../debug.h"
#include "../hal/console.h"
#include "../fs/fat32.h"

/* Embedded user ELF symbols */
extern char _binary_build_user_elf_start[];
extern char _binary_build_user_elf_end[];

/* Assembly trampoline */
extern void switch_to_user(unsigned long entry, unsigned long ustack,
                           struct trap_frame *kctx);
extern void set_sscratch(unsigned long addr);

/* Saved kernel context for SYS_EXIT return (exported for exec) */
struct trap_frame saved_kctx;

/* Per-call saved registers for explicit return after nested sret.
 * We capture these before the compiler's prologue modifies them
 * by using a small assembly trampoline. */
unsigned long ldr_ra, ldr_sp, ldr_gp, ldr_tp;
unsigned long ldr_s0, ldr_s1, ldr_s2, ldr_s3, ldr_s4;
unsigned long ldr_s5, ldr_s6, ldr_s7, ldr_s8, ldr_s9;
unsigned long ldr_s10, ldr_s11;

/* Forward */
static unsigned long map_user_page(unsigned long va, unsigned long flags);
int load_elf_from_memory(const char *elf_data, unsigned int elf_size,
                         unsigned long *entry_out);

/*
 * Load an ELF from a memory buffer and enter user mode.
 * Returns after the user program exits (SYS_EXIT).
 */
void loader_run_elf(const char *elf_data, unsigned int elf_size,
                    unsigned long ustack)
{
    unsigned long entry;

    if (load_elf_from_memory(elf_data, elf_size, &entry) != 0) {
        kprintf("loader: ELF parse failed\n");
        return;
    }

    /* Map two stack pages at and above ustack */
    {
        unsigned long spg = ustack & ~(PAGE_SIZE - 1UL);
        map_user_page(spg - PAGE_SIZE, PTE_RW | PTE_U);
        map_user_page(spg, PTE_RW | PTE_U);
    }

    /* Allocate process PCB and mark as init */
    struct proc *p = proc_alloc();
    if (p) {
        p->name[0] = 'u'; p->name[1] = 's'; p->name[2] = 'h';
        p->name[3] = '\0';
        p->is_init = 1;
        sched_set_current(p);
    }

    kprintf("loader: entry=0x%lx stack=0x%lx\n", entry, ustack);

    __asm__ volatile("csrci sstatus, 2");  /* disable IRQs */
    switch_to_user(entry, ustack, &saved_kctx);

    /* Cleanup after SYS_EXIT */
    if (p) {
        timerq_remove(p);
        sched_remove(p);
        proc_free(p);
    }
    { extern void sched_reset_to_idle(void); sched_reset_to_idle(); }

    kprintf("\n=== Returned from ush ===\n");
}

/*
 * loader_restore_kernel: called from SYS_EXIT to return to kernel.
 */
void loader_restore_kernel(struct trap_frame *tf)
{
    tf->ra      = saved_kctx.ra;
    tf->sp      = saved_kctx.sp;
    tf->gp      = saved_kctx.gp;
    tf->tp      = saved_kctx.tp;
    tf->s0      = saved_kctx.s0;
    tf->s1      = saved_kctx.s1;
    tf->s2      = saved_kctx.s2;
    tf->s3      = saved_kctx.s3;
    tf->s4      = saved_kctx.s4;
    tf->s5      = saved_kctx.s5;
    tf->s6      = saved_kctx.s6;
    tf->s7      = saved_kctx.s7;
    tf->s8      = saved_kctx.s8;
    tf->s9      = saved_kctx.s9;
    tf->s10     = saved_kctx.s10;
    tf->s11     = saved_kctx.s11;
    tf->sepc    = saved_kctx.sepc;
    tf->sstatus = (saved_kctx.sstatus | (1UL << 8)) & ~(1UL << 5);
}

/* --- Internal: ELF loading from memory buffer --- */

typedef struct {
    unsigned char  e_ident[16];
    unsigned short e_type, e_machine;
    unsigned int   e_version;
    unsigned long  e_entry, e_phoff, e_shoff;
    unsigned int   e_flags;
    unsigned short e_ehsize, e_phentsize, e_phnum;
    unsigned short e_shentsize, e_shnum, e_shstrndx;
} __attribute__((packed)) Elf64_Ehdr;

int load_elf_from_memory(const char *elf_data, unsigned int elf_size,
                         unsigned long *entry_out)
{
    (void)elf_size;
    Elf64_Ehdr *ehdr = (Elf64_Ehdr *)elf_data;

    if (ehdr->e_ident[0] != 0x7f || ehdr->e_ident[1] != 'E' ||
        ehdr->e_ident[2] != 'L'  || ehdr->e_ident[3] != 'F') {
        kprintf("loader: bad ELF magic [%d %d %d %d]\n",
                (int)ehdr->e_ident[0], (int)ehdr->e_ident[1],
                (int)ehdr->e_ident[2], (int)ehdr->e_ident[3]);
        return -1;
    }

    *entry_out = ehdr->e_entry;

    int i;
    for (i = 0; i < ehdr->e_phnum; i++) {
        Elf64_Phdr *ph = (Elf64_Phdr *)(elf_data + ehdr->e_phoff + i * ehdr->e_phentsize);
        if (ph->p_type != PT_LOAD) continue;

        unsigned long va     = ph->p_vaddr;
        unsigned long filesz = ph->p_filesz;
        unsigned long memsz  = ph->p_memsz;
        unsigned long flags  = PTE_U;
        if (ph->p_flags & PF_R) flags |= PTE_R;
        if (ph->p_flags & PF_W) flags |= PTE_W;
        if (ph->p_flags & PF_X) flags |= PTE_X;

        unsigned long pg = va & ~(PAGE_SIZE - 1);
        unsigned long end = va + memsz;

        while (pg < end) {
            unsigned long pa = map_user_page(pg, flags);
            if (!pa) return -1;

            /* Copy from ELF */
            unsigned long copy_start = (va > pg) ? va : pg;
            unsigned long copy_end   = (va + filesz < pg + PAGE_SIZE)
                                       ? (va + filesz) : (pg + PAGE_SIZE);
            if (copy_start < copy_end) {
                unsigned long off   = ph->p_offset + (copy_start - va);
                unsigned long dst   = copy_start - pg;
                unsigned long len   = copy_end - copy_start;
                unsigned long k;
                for (k = 0; k < len; k++)
                    ((unsigned char *)pa)[dst + k] = elf_data[off + k];
            }

            /* Zero BSS */
            if (filesz < memsz) {
                unsigned long bss_start = (va + filesz > pg) ? (va + filesz) : pg;
                unsigned long bss_end   = (va + memsz < pg + PAGE_SIZE)
                                          ? (va + memsz) : (pg + PAGE_SIZE);
                if (bss_start < bss_end) {
                    unsigned long k;
                    for (k = bss_start - pg; k < bss_end - pg; k++)
                        ((unsigned char *)pa)[k] = 0;
                }
            }
            pg += PAGE_SIZE;
        }
    }
    return 0;
}

static unsigned long map_user_page(unsigned long va, unsigned long flags)
{
    void *pa = alloc_page();
    if (!pa) return 0;
    if (vm_map_page(va, (unsigned long)pa, flags) != 0) {
        free_page(pa);
        return 0;
    }
    return (unsigned long)pa;
}

/* --- Legacy embedded loader (for loadtest compatibility) --- */

/*
 * Load ELF for a child process (used by exec).
 * Maps pages, copies segments, sets child->saved_tf.
 * Returns entry point, or 0 on error.
 */
unsigned long load_elf_for_child(const char *elf_data, unsigned int elf_size,
                                  struct proc *child)
{
    unsigned long entry;

    if (load_elf_from_memory(elf_data, elf_size, &entry) != 0)
        return 0;

    /* Set up child's saved_tf for first run */
    for (int i = 0; i < (int)sizeof(child->saved_tf) / (int)sizeof(unsigned long); i++)
        ((unsigned long *)&child->saved_tf)[i] = 0;

    child->saved_tf.sepc    = entry;
    child->saved_tf.sp      = 0x22000UL;  /* new stack top */
    child->saved_tf.sstatus = (1UL << 5); /* SPIE=1, SPP=0 → U-mode */

    /* Map stack pages for the child */
    map_user_page(0x1E000, PTE_RW | PTE_U);
    map_user_page(0x1F000, PTE_RW | PTE_U);
    map_user_page(0x20000, PTE_RW | PTE_U);
    map_user_page(0x21000, PTE_RW | PTE_U);

    child->state = PROC_READY;
    sched_enqueue(child);

    return entry;
}

void loader_run_embedded(void)
{
    unsigned long size = (unsigned long)_binary_build_user_elf_end
                       - (unsigned long)_binary_build_user_elf_start;
    loader_run_elf(_binary_build_user_elf_start, (unsigned int)size, 0x13000UL);
}
