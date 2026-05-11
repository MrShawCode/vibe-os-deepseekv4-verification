/*
 * MyVibeOS DTB RAM Discovery
 *
 * Minimal Device Tree Blob parser.  Walks the FDT structure block
 * to locate the /memory node and extract its "reg" property which
 * gives [base_address, size] of the main physical RAM.
 *
 * DTB is always big-endian; this parser byte-swaps all multi-byte
 * values to the host (little-endian RISC-V) byte order.
 */

#include "dtbrsrv.h"
#include "../log.h"

/* FDT header offsets (in 32-bit words) */
#define FDT_HDR_MAGIC          0
#define FDT_HDR_TOTALSIZE      1
#define FDT_HDR_OFF_STRUCT     2
#define FDT_HDR_OFF_STRINGS    3
#define FDT_HDR_OFF_MEMRSV     4
#define FDT_HDR_VERSION        5

/* FDT tokens (big-endian on disk) */
#define FDT_BEGIN_NODE  0x00000001U
#define FDT_END_NODE    0x00000002U
#define FDT_PROP        0x00000003U
#define FDT_NOP         0x00000004U
#define FDT_END         0x00000009U

/* Fallback RAM size if DTB parsing fails: 128 MiB */
#define FALLBACK_RAM_BASE  0x80000000UL
#define FALLBACK_RAM_SIZE  (128UL * 1024 * 1024)

/* Byte-swap helpers: DTB is big-endian, host is little-endian */
static inline unsigned int fdt32_ld(const unsigned int *p)
{
    unsigned int x = *p;
    return ((x & 0xFFU) << 24) | ((x & 0xFF00U) << 8) |
           ((x & 0xFF0000U) >> 8) | ((x & 0xFF000000U) >> 24);
}

static inline unsigned long fdt64_ld(const unsigned long *p)
{
    unsigned long x = *p;
    return ((x & 0xFFUL) << 56) | ((x & 0xFF00UL) << 40) |
           ((x & 0xFF0000UL) << 24) | ((x & 0xFF000000UL) << 8) |
           ((x >> 8)  & 0xFF000000UL) | ((x >> 24) & 0xFF0000UL) |
           ((x >> 40) & 0xFF00UL) | ((x >> 56) & 0xFFUL);
}

/* Simple string comparison (no libc) */
static int my_strncmp(const char *a, const char *b, int n)
{
    while (n-- > 0) {
        if (*a != *b) return (unsigned char)*a - (unsigned char)*b;
        if (*a == '\0') return 0;
        a++; b++;
    }
    return 0;
}

static int my_strlen(const char *s)
{
    int n = 0;
    while (*s++) n++;
    return n;
}

/*
 * Walk the FDT structure block looking for the /memory node.
 * When found, extract its "reg" property: two 64-bit values
 * (base address and size).
 */
static int dtb_find_memory(const void *fdt,
                           unsigned long *base_out,
                           unsigned long *size_out)
{
    const unsigned int *hdr = (const unsigned int *)fdt;
    unsigned int off_struct, off_strings;
    const unsigned int *sp;
    const char *ss;
    int depth = 0;
    int found = 0;

    /* Validate magic */
    if (fdt32_ld(&hdr[FDT_HDR_MAGIC]) != 0xD00DFEEDU) {
        kprintf("  DTB: bad magic 0x%x\n", fdt32_ld(&hdr[FDT_HDR_MAGIC]));
        return -1;
    }

    off_struct  = fdt32_ld(&hdr[FDT_HDR_OFF_STRUCT]);
    off_strings = fdt32_ld(&hdr[FDT_HDR_OFF_STRINGS]);

    sp = (const unsigned int *)((const unsigned char *)fdt + off_struct);
    ss = (const char *)fdt + off_strings;

    kprintf("  DTB: magic OK, struct@0x%lx strings@0x%lx\n",
            (unsigned long)off_struct, (unsigned long)off_strings);

    /* Depth-first walk of the structure block */
    for (;;) {
        unsigned int token = fdt32_ld(sp);
        sp++;

        switch (token) {

        case FDT_BEGIN_NODE: {
            const char *name = (const char *)sp;
            int nlen = my_strlen(name);
            /* Advance past name + 4-byte alignment padding */
            sp = (const unsigned int *)((const unsigned char *)sp +
                                        (((unsigned int)nlen + 4) & ~3U));
            depth++;

            /* Check if this is a "memory" node (name "memory" or "memory@...") */
            if (my_strncmp(name, "memory", 6) == 0) {
                char c = name[6];
                if (c == '\0' || c == '@') {
                    /* Entering /memory — remember depth */
                    found = 1;
                }
            }
            break;
        }

        case FDT_END_NODE:
            depth--;
            found = 0;  /* left the memory node if we were in it */
            break;

        case FDT_PROP: {
            unsigned int  len     = fdt32_ld(sp);     sp++;
            unsigned int  nameoff = fdt32_ld(sp);     sp++;
            const char   *propname = ss + nameoff;

            if (found && my_strncmp(propname, "reg", 3) == 0 && propname[3] == '\0') {
                /* "reg" property of /memory: two u64 values */
                if (len >= 16) {
                    const unsigned long *val = (const unsigned long *)sp;
                    *base_out = fdt64_ld(&val[0]);
                    *size_out = fdt64_ld(&val[1]);
                    return 0;
                }
            }

            /* Advance over property value + 4-byte alignment */
            sp = (const unsigned int *)((const unsigned char *)sp +
                                        ((len + 3) & ~3U));
            break;
        }

        case FDT_NOP:
            break;

        case FDT_END:
            return -1;  /* reached end without finding /memory */

        default:
            kprintf("  DTB: unexpected token 0x%x at depth %d\n", token, depth);
            return -1;
        }
    }
}

/* --- Public API --- */

dtb_ram_info_t dtb_probe_ram(unsigned long dtb_addr)
{
    dtb_ram_info_t info;
    info.dtb_addr = dtb_addr;
    info.valid    = 0;
    info.ram_base = FALLBACK_RAM_BASE;
    info.ram_size = FALLBACK_RAM_SIZE;

    if (dtb_addr == 0) {
        kprintf("  DTB: NULL address, using fallback\n");
        return info;
    }

    int rc = dtb_find_memory((const void *)dtb_addr,
                             &info.ram_base, &info.ram_size);
    if (rc == 0) {
        info.valid = 1;
    } else {
        kprintf("  DTB: /memory not found, using fallback (%lu MB)\n",
                info.ram_size / (1024 * 1024));
    }

    return info;
}

void dtb_dump_info(const dtb_ram_info_t *info)
{
    kprintf("\n");
    kprintf("--- DTB RAM Probe ---\n");
    kprintf("DTB address  : 0x%lx\n", info->dtb_addr);
    kprintf("Parse result : %s\n", info->valid ? "SUCCESS" : "FALLBACK");
    kprintf("RAM base     : 0x%lx\n", info->ram_base);
    kprintf("RAM size     : %lu MB (%lu bytes)\n",
            info->ram_size / (1024 * 1024), info->ram_size);
    kprintf("---------------------\n");
}
