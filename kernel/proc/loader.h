/*
 * MyVibeOS User Program Loader
 *
 * Parses the embedded ELF, maps user pages into the shared kernel
 * page table (with U=1), copies segment data, and switches to
 * user mode via an assembly trampoline.
 */

#ifndef _LOADER_H
#define _LOADER_H

#include "../mm/vm.h"
#include "../trap/trap.h"

struct proc;

/* Exported trap frame (for switch.S to use as sscratch) */
extern struct trap_frame tf_area;

/* ELF64 program header */
typedef struct {
    unsigned int   p_type;
    unsigned int   p_flags;
    unsigned long  p_offset;
    unsigned long  p_vaddr;
    unsigned long  p_paddr;
    unsigned long  p_filesz;
    unsigned long  p_memsz;
    unsigned long  p_align;
} __attribute__((packed)) Elf64_Phdr;

#define PT_LOAD     1
#define PF_X        1
#define PF_W        2
#define PF_R        4

/*
 * Load an ELF from a memory buffer into user pages and run it.
 * Returns after the program exits (via SYS_EXIT).
 * ustack = user stack pointer (top of stack).
 */
void loader_run_elf(const char *elf_data, unsigned int elf_size,
                    unsigned long ustack);

/* Load ELF pages for a child process.  Returns entry point, or 0 on error.
 * Sets child->saved_tf.sepc and child->saved_tf.sp. */
unsigned long load_elf_for_child(const char *elf_data, unsigned int elf_size,
                                  struct proc *child);

/*
 * Load the embedded user ELF into user-accessible pages
 * and switch to user mode to run it.  Returns after the user
 * program exits (via SYS_EXIT).
 */
void loader_run_embedded(void);

/*
 * Restore the kernel context from the saved kernel trap frame.
 * Called from the trap handler on SYS_EXIT to return to the kernel.
 */
void loader_restore_kernel(struct trap_frame *tf);

/* Load ELF pages into user space (map + copy), return 0 on success.
 * Does NOT enter user mode — call this to reload a program's pages. */
int load_elf_from_memory(const char *elf_data, unsigned int elf_size,
                         unsigned long *entry_out);

#endif /* _LOADER_H */
