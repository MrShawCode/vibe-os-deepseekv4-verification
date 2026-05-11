/*
 * MyVibeOS Device Registry
 *
 * Maintains a static array of struct device.  Drivers call
 * device_register() during boot-time probe to add themselves.
 */

#include "device.h"
#include "../log.h"

/* --- Static device table --- */
static struct device devices[MAX_DEVICES];
static int device_count;

/* --- Helpers --- */

static const char *device_type_str(device_type_t t)
{
    switch (t) {
    case DEV_BLOCK: return "BLOCK";
    case DEV_NET:   return "NET";
    case DEV_CHAR:  return "CHAR";
    default:        return "OTHER";
    }
}

static const char *device_state_str(device_state_t s)
{
    switch (s) {
    case DEV_EMPTY:  return "EMPTY";
    case DEV_PROBED: return "PROBED";
    case DEV_INIT:   return "INIT";
    case DEV_READY:  return "READY";
    case DEV_ERROR:  return "ERROR";
    default:         return "?";
    }
}

/* --- Public API --- */

void device_init(void)
{
    int i;
    for (i = 0; i < MAX_DEVICES; i++) {
        devices[i].id    = i;
        devices[i].type  = DEV_NONE;
        devices[i].state = DEV_EMPTY;
        devices[i].flags = 0;
        devices[i].name[0] = '\0';
        devices[i].mmio_base = 0;
        devices[i].irq    = 0;
        devices[i].drv_priv = (void *)0;
    }
    device_count = 0;
    kprintf("  Device registry initialised (%d slots)\n", MAX_DEVICES);
}

int device_register(device_type_t type, const char *name,
                    unsigned long mmio_base, unsigned int irq,
                    unsigned int flags)
{
    int i;
    const char *s;

    if (device_count >= MAX_DEVICES) {
        kprintf("[dev] registry full, cannot register '%s'\n", name);
        return -1;
    }

    i = device_count++;
    devices[i].type      = type;
    devices[i].state     = DEV_PROBED;
    devices[i].flags     = flags;
    devices[i].mmio_base = mmio_base;
    devices[i].irq       = irq;
    devices[i].drv_priv  = (void *)0;

    /* Copy name (truncate if needed) */
    s = name;
    int ni = 0;
    while (*s && ni < 31) devices[i].name[ni++] = *s++;
    devices[i].name[ni] = '\0';

    kprintf("[dev] registered %s '%s' @ 0x%lx irq=%d flags=0x%lx\n",
            device_type_str(type), devices[i].name,
            mmio_base, irq, (unsigned long)flags);
    return i;
}

struct device *device_get(int id)
{
    if (id < 0 || id >= device_count) return (struct device *)0;
    return &devices[id];
}

struct device *device_find_by_type(device_type_t t)
{
    int i;
    for (i = 0; i < device_count; i++) {
        if (devices[i].type == t) return &devices[i];
    }
    return (struct device *)0;
}

void device_set_state(int id, device_state_t st)
{
    if (id < 0 || id >= device_count) return;
    devices[id].state = st;
}

void device_dump_registry(void)
{
    int i;

    kprintf("\n--- Device Registry ---\n");
    kprintf("ID  Type   State   Flags    MMIO          IRQ  Name\n");
    kprintf("--- ------ ------- -------- ------------- ---- ----------------\n");

    for (i = 0; i < device_count; i++) {
        struct device *d = &devices[i];
        kprintf(" %-3d %-6s %-7s 0x%-4lx 0x%-11lx %-4d %s\n",
                d->id,
                device_type_str(d->type),
                device_state_str(d->state),
                (unsigned long)d->flags,
                d->mmio_base,
                d->irq,
                d->name);
    }

    if (device_count == 0) {
        kprintf("  (no devices registered)\n");
    }
    kprintf("------------------------\n\n");
}
