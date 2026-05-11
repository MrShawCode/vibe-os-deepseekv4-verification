/*
 * MyVibeOS Device Management Layer
 *
 * Provides a unified device registry, device types, states,
 * and a common probe/init model.  All hardware devices are
 * registered here so that upper layers (VFS, network stack)
 * can discover them without platform-specific code.
 *
 * Platform target: QEMU riscv64 virt (single-platform, no
 * platform abstraction needed).
 */

#ifndef _DEVICE_H
#define _DEVICE_H

/* --- Device Types --- */
typedef enum {
    DEV_NONE      = 0,
    DEV_BLOCK     = 1,   /* block device (ramdisk, virtio-blk) */
    DEV_NET       = 2,   /* network device (virtio-net) */
    DEV_CHAR      = 3,   /* character device (UART) */
    DEV_OTHER     = 9,
} device_type_t;

/* --- Device States --- */
typedef enum {
    DEV_EMPTY     = 0,   /* slot unused */
    DEV_PROBED    = 1,   /* hardware detected, MMIO regs found */
    DEV_INIT      = 2,   /* driver initialised, IRQ registered */
    DEV_READY     = 3,   /* fully operational */
    DEV_ERROR     = 4,   /* initialisation failed */
} device_state_t;

/* --- Device Flags --- */
#define DEV_FLAG_MMIO    (1 << 0)   /* MMIO-mapped registers */
#define DEV_FLAG_VIRTIO  (1 << 1)   /* virtio transport */
#define DEV_FLAG_DMA     (1 << 2)   /* uses DMA */

/* Maximum number of registered devices */
#define MAX_DEVICES     16

/* --- Device Object --- */
struct device {
    int              id;               /* index in registry */
    device_type_t    type;
    device_state_t   state;
    unsigned int     flags;
    char             name[32];         /* human-readable name */
    unsigned long    mmio_base;        /* MMIO base address (0 if none) */
    unsigned int     irq;              /* assigned IRQ (0 if none) */
    void            *drv_priv;         /* driver-private data */
};

/* --- Public API --- */

/* Initialise the device registry (call once at boot). */
void device_init(void);

/* Register a new device.  Returns index on success, -1 on failure. */
int  device_register(device_type_t type, const char *name,
                     unsigned long mmio_base, unsigned int irq,
                     unsigned int flags);

/* Look up a device by index.  Returns NULL if out of range. */
struct device *device_get(int id);

/* Find the first device of a given type.  Returns NULL if none. */
struct device *device_find_by_type(device_type_t t);

/* Mark a device's state. */
void device_set_state(int id, device_state_t st);

/* Dump the full device registry (kernel shell). */
void device_dump_registry(void);

#endif /* _DEVICE_H */
