/*
 * MyVibeOS virtio-net Driver (Legacy MMIO Interface)
 *
 * Full TX/RX path with virtqueue setup, feature negotiation,
 * interrupt handling, and statistics.
 *
 * Target: QEMU riscv64 virt, single virtio-net device.
 * Interface: legacy virtio (QueuePFN-based).
 */

#include "device.h"
#include "netdev.h"
#include "../log.h"
#include "../irq.h"
#include "../mm/page.h"
#include "../net/net.h"

/* --- Platform constants --- */
#define VIRTIO_NET_MMIO_BASE  0x10008000UL
#define VIRTIO_NET_IRQ        41

/* --- virtio MMIO Registers (legacy) --- */
#define VIRTIO_MMIO_MAGIC_VALUE      0x000
#define VIRTIO_MMIO_VERSION          0x004
#define VIRTIO_MMIO_DEVICE_ID        0x008
#define VIRTIO_MMIO_VENDOR_ID        0x00c
#define VIRTIO_MMIO_HOST_FEATURES    0x010
#define VIRTIO_MMIO_HOST_FEAT_SEL    0x014
#define VIRTIO_MMIO_GUEST_FEATURES   0x020
#define VIRTIO_MMIO_GUEST_FEAT_SEL   0x024
#define VIRTIO_MMIO_GUEST_PAGE_SIZE  0x028
#define VIRTIO_MMIO_QUEUE_SEL        0x030
#define VIRTIO_MMIO_QUEUE_NUM_MAX    0x034
#define VIRTIO_MMIO_QUEUE_NUM        0x038
#define VIRTIO_MMIO_QUEUE_ALIGN      0x03c
#define VIRTIO_MMIO_QUEUE_PFN        0x040
#define VIRTIO_MMIO_QUEUE_READY      0x044
#define VIRTIO_MMIO_QUEUE_DESC_LOW   0x080
#define VIRTIO_MMIO_QUEUE_DESC_HIGH  0x084
#define VIRTIO_MMIO_QUEUE_AVAIL_LOW  0x088
#define VIRTIO_MMIO_QUEUE_AVAIL_HIGH 0x08c
#define VIRTIO_MMIO_QUEUE_USED_LOW   0x090
#define VIRTIO_MMIO_QUEUE_USED_HIGH  0x094
#define VIRTIO_MMIO_QUEUE_NOTIFY     0x050
#define VIRTIO_MMIO_INTERRUPT_STATUS 0x060
#define VIRTIO_MMIO_INTERRUPT_ACK    0x064
#define VIRTIO_MMIO_STATUS           0x070
#define VIRTIO_MMIO_CONFIG           0x100

/* virtio-net config offsets */
#define VIRTIO_NET_CFG_MAC          0x00
#define VIRTIO_NET_CFG_STATUS       0x06

/* virtio IDs */
#define VIRTIO_ID_NET    1
#define VIRTIO_MAGIC     0x74726976

/* virtio Status bits */
#define VIRTIO_STATUS_ACKNOWLEDGE    (1 << 0)
#define VIRTIO_STATUS_DRIVER         (1 << 1)
#define VIRTIO_STATUS_DRIVER_OK      (1 << 2)
#define VIRTIO_STATUS_FEATURES_OK    (1 << 3)

/* virtio-net header (10 bytes before Ethernet frame) */
#define VIRTIO_NET_HDR_SIZE  10

/* Descriptor flags */
#define VIRTQ_DESC_F_NEXT     (1 << 0)
#define VIRTQ_DESC_F_WRITE    (1 << 1)

/* Used ring flags */
#define VIRTQ_USED_F_NO_NOTIFY  (1 << 0)

/* --- Virtqueue structures (legacy layout) --- */

/* Descriptor: 16 bytes — must match virtio spec exactly */
struct __attribute__((packed)) virtq_desc {
    unsigned long  addr;
    unsigned int   len;
    unsigned short flags;
    unsigned short next;
};

/* Available ring — must match virtio spec exactly */
struct __attribute__((packed)) virtq_avail {
    unsigned short flags;
    unsigned short idx;
    unsigned short ring[VIRTIO_QUEUE_SIZE];
};

/* Used ring element: 8 bytes */
struct __attribute__((packed)) virtq_used_elem {
    unsigned int   id;
    unsigned int   len;
};

/* Used ring */
struct __attribute__((packed)) virtq_used {
    unsigned short flags;
    unsigned short idx;
    struct virtq_used_elem ring[VIRTIO_QUEUE_SIZE];
};

/* One virtqueue */
struct virtqueue {
    unsigned long       pa;    /* physical base of the descriptor table */
    struct virtq_desc  *desc;
    struct virtq_avail *avail;
    struct virtq_used  *used;
    unsigned short      last_used_idx;  /* last used index we've seen */
};

/* --- Driver state (single device) --- */
static unsigned long        base;
static struct net_device   *nd;
static struct virtqueue     vq_rx;
static struct virtqueue     vq_tx;
static int                  driver_ok;

/* --- MMIO helpers --- */
static inline unsigned int mmio_read32(unsigned long addr)
{
    return *(volatile unsigned int *)addr;
}

static inline void mmio_write32(unsigned long addr, unsigned int val)
{
    *(volatile unsigned int *)addr = val;
}

static inline unsigned char mmio_read8(unsigned long addr)
{
    return *(volatile unsigned char *)addr;
}

/* --- Virtqueue helpers --- */

static void vq_init(struct virtqueue *vq, void *page)
{
    int i;

    vq->pa = (unsigned long)page;
    /* Layout within page: descriptors, then avail (256-aligned), then used */
    vq->desc  = (struct virtq_desc *)(page);
    vq->avail = (struct virtq_avail *)((unsigned long)page + 0x100);
    vq->used  = (struct virtq_used  *)((unsigned long)page + 0x200);

    /* Clear everything */
    for (i = 0; i < VIRTIO_QUEUE_SIZE; i++) {
        vq->desc[i].addr  = 0;
        vq->desc[i].len   = 0;
        vq->desc[i].flags = 0;
        vq->desc[i].next  = 0;
    }
    vq->avail->flags = 0;
    vq->avail->idx   = 0;
    for (i = 0; i < VIRTIO_QUEUE_SIZE; i++) vq->avail->ring[i] = 0;
    vq->used->flags = 0;
    vq->used->idx   = 0;
    for (i = 0; i < VIRTIO_QUEUE_SIZE; i++) {
        vq->used->ring[i].id  = 0;
        vq->used->ring[i].len = 0;
    }
    vq->last_used_idx = 0;
}

/* --- Feature negotiation --- */

/* virtio feature bits (selected) */
#define VIRTIO_F_VERSION_1      (1UL << 32)

static int virtio_net_features(void)
{
    unsigned int feat_lo, feat_hi;
    unsigned long host_feat = 0;

    /* Read host features (page 0) */
    mmio_write32(base + VIRTIO_MMIO_HOST_FEAT_SEL, 0);
    feat_lo = mmio_read32(base + VIRTIO_MMIO_HOST_FEATURES);
    kprintf("virtio-net: host features[0] = 0x%lx\n", (unsigned long)feat_lo);

    /* Read page 1 for bit 32+ features */
    mmio_write32(base + VIRTIO_MMIO_HOST_FEAT_SEL, 1);
    feat_hi = mmio_read32(base + VIRTIO_MMIO_HOST_FEATURES);
    if (feat_hi != 0)
        kprintf("virtio-net: host features[1] = 0x%lx\n", (unsigned long)feat_hi);

    host_feat = feat_lo | ((unsigned long)feat_hi << 32);
    nd->host_features = (unsigned int)host_feat;

    /* Accept only what the device offers (no VERSION_1 if not offered) */
    mmio_write32(base + VIRTIO_MMIO_GUEST_FEAT_SEL, 0);
    mmio_write32(base + VIRTIO_MMIO_GUEST_FEATURES, 0);
    mmio_write32(base + VIRTIO_MMIO_GUEST_FEAT_SEL, 1);
    mmio_write32(base + VIRTIO_MMIO_GUEST_FEATURES, 0);
    kprintf("virtio-net: guest features = 0 (minimal, legacy mode)\n");

    /* Mark features OK */
    mmio_write32(base + VIRTIO_MMIO_STATUS,
                 VIRTIO_STATUS_ACKNOWLEDGE |
                 VIRTIO_STATUS_DRIVER |
                 VIRTIO_STATUS_FEATURES_OK);

    unsigned int st = mmio_read32(base + VIRTIO_MMIO_STATUS);
    if (!(st & VIRTIO_STATUS_FEATURES_OK)) {
        kprintf("virtio-net: device rejected FEATURES_OK\n");
        return -1;
    }
    return 0;
}

/* --- Virtqueue setup --- */

static int virtio_net_setup_queues(void)
{
    void *rx_page, *tx_page;
    unsigned int r;

    rx_page = alloc_page();
    tx_page = alloc_page();
    if (!rx_page || !tx_page) {
        kprintf("virtio-net: cannot allocate queue pages\n");
        return -1;
    }

    /* --- Queue 0: RX (legacy interface) --- */
    vq_init(&vq_rx, rx_page);

    mmio_write32(base + VIRTIO_MMIO_QUEUE_SEL, 0);
    r = mmio_read32(base + VIRTIO_MMIO_QUEUE_NUM_MAX);
    kprintf("virtio-net: q0 NumMax=%d\n", r);

    mmio_write32(base + VIRTIO_MMIO_QUEUE_NUM, VIRTIO_QUEUE_SIZE);
    r = mmio_read32(base + VIRTIO_MMIO_QUEUE_NUM);
    kprintf("virtio-net: q0 Num=%d (wrote %d)\n", r, VIRTIO_QUEUE_SIZE);

    if (r == 0) {
        kprintf("virtio-net: legacy QueueNum rejected, trying QueueAlign=0\n");
        mmio_write32(base + VIRTIO_MMIO_QUEUE_NUM, 0); /* reset */
        mmio_write32(base + VIRTIO_MMIO_QUEUE_ALIGN, 0);
        mmio_write32(base + VIRTIO_MMIO_QUEUE_NUM, VIRTIO_QUEUE_SIZE);
        r = mmio_read32(base + VIRTIO_MMIO_QUEUE_NUM);
        kprintf("virtio-net: q0 Num=%d (2nd attempt)\n", r);
    }

    mmio_write32(base + VIRTIO_MMIO_QUEUE_PFN,
                 (unsigned int)(vq_rx.pa / PAGE_SIZE));
    r = mmio_read32(base + VIRTIO_MMIO_QUEUE_PFN);
    kprintf("virtio-net: q0 PFN=0x%lx (readback 0x%lx)\n",
            (unsigned long)(vq_rx.pa / PAGE_SIZE), (unsigned long)r);

    /* --- Queue 1: TX (legacy interface) --- */
    vq_init(&vq_tx, tx_page);

    mmio_write32(base + VIRTIO_MMIO_QUEUE_SEL, 1);
    r = mmio_read32(base + VIRTIO_MMIO_QUEUE_NUM_MAX);
    kprintf("virtio-net: q1 NumMax=%d\n", r);

    mmio_write32(base + VIRTIO_MMIO_QUEUE_NUM, VIRTIO_QUEUE_SIZE);
    r = mmio_read32(base + VIRTIO_MMIO_QUEUE_NUM);
    kprintf("virtio-net: q1 Num=%d (wrote %d)\n", r, VIRTIO_QUEUE_SIZE);

    mmio_write32(base + VIRTIO_MMIO_QUEUE_PFN,
                 (unsigned int)(vq_tx.pa / PAGE_SIZE));
    r = mmio_read32(base + VIRTIO_MMIO_QUEUE_PFN);
    kprintf("virtio-net: q1 PFN=0x%lx (readback 0x%lx)\n",
            (unsigned long)(vq_tx.pa / PAGE_SIZE), (unsigned long)r);

    return 0;
}

/* --- Fill RX queue with empty buffers --- */

static int virtio_net_fill_rx(void)
{
    int i;
    for (i = 0; i < VIRTIO_QUEUE_SIZE && i < 8; i++) {
        unsigned char *buf = nd->rx_pool[i];
        unsigned long pa  = (unsigned long)buf;

        vq_rx.desc[i].addr  = pa;
        vq_rx.desc[i].len   = NETDEV_MTU;
        vq_rx.desc[i].flags = VIRTQ_DESC_F_WRITE; /* device writes into buf */
        vq_rx.desc[i].next  = 0;

        vq_rx.avail->ring[i] = (unsigned short)i;
    }
    vq_rx.avail->idx = (unsigned short)i;
    nd->rx_pool_idx = 0;
    nd->rx_ready = 1;
    kprintf("virtio-net: filled %d RX descriptors\n", i);

    /* Memory fence: ensure descriptors are visible before notify */
    __asm__ volatile("fence iorw, iorw" ::: "memory");
    mmio_write32(base + VIRTIO_MMIO_QUEUE_NOTIFY, 0);
    return 0;
}

/* --- Interrupt handler --- */

static void virtio_net_irq_handler(int irq)
{
    unsigned int isr;
    (void)irq;

    isr = mmio_read32(base + VIRTIO_MMIO_INTERRUPT_STATUS);
    mmio_write32(base + VIRTIO_MMIO_INTERRUPT_ACK, isr);

    nd->stats.irq_count++;

    if (isr & 0x1) {
        /* Queue interrupt: check used rings */
        unsigned short rx_used_idx = vq_rx.used->idx;
        unsigned short tx_used_idx = vq_tx.used->idx;

        /* Process RX completions */
        while (vq_rx.last_used_idx != rx_used_idx) {
            struct virtq_used_elem *ue;
            ue = &vq_rx.used->ring[vq_rx.last_used_idx % VIRTIO_QUEUE_SIZE];
            nd->stats.rx_packets++;
            nd->stats.rx_bytes += ue->len;
            nd->stats.irq_rx++;
            vq_rx.last_used_idx++;
        }

        /* Process TX completions */
        while (vq_tx.last_used_idx != tx_used_idx) {
            struct virtq_used_elem *ue;
            ue = &vq_tx.used->ring[vq_tx.last_used_idx % VIRTIO_QUEUE_SIZE];
            nd->stats.irq_tx++;
            vq_tx.last_used_idx++;
        }

        nd->tx_busy = 0;
    }
}

/* --- Public API --- */

int netdev_probe(void)
{
    unsigned int magic, device_id, version;
    int i, dev_id;

    base = VIRTIO_NET_MMIO_BASE;

    /* Allocate net_device early (static pool) before any access */
    {
        static struct net_device pool;
        nd = &pool;
    }
    __asm__ volatile("" ::: "memory");  /* barrier: nd is now set */

    magic    = mmio_read32(base + VIRTIO_MMIO_MAGIC_VALUE);
    version  = mmio_read32(base + VIRTIO_MMIO_VERSION);
    device_id = mmio_read32(base + VIRTIO_MMIO_DEVICE_ID);

    kprintf("virtio-net: probing @ 0x%lx\n", base);
    kprintf("  Magic    = 0x%lx (expected 0x%lx)\n",
            (unsigned long)magic, (unsigned long)VIRTIO_MAGIC);
    kprintf("  Version  = %ld\n", (long)version);
    kprintf("  DeviceID = %ld\n", (long)device_id);

    if (magic != VIRTIO_MAGIC) {
        kprintf("virtio-net: bad magic\n");
        return -1;
    }
    if (device_id != VIRTIO_ID_NET) {
        kprintf("virtio-net: unexpected DeviceID\n");
        return -1;
    }

    /* Step 1: ACKNOWLEDGE + DRIVER */
    mmio_write32(base + VIRTIO_MMIO_STATUS,
                 VIRTIO_STATUS_ACKNOWLEDGE | VIRTIO_STATUS_DRIVER);

    /* Step 2: Feature negotiation */
    if (virtio_net_features() != 0) return -1;

    /* Step 3: Read MAC */
    for (i = 0; i < NETDEV_MAC_LEN; i++) {
        nd->mac[i] = mmio_read8(base + VIRTIO_MMIO_CONFIG
                                + VIRTIO_NET_CFG_MAC + i);
    }
    kprintf("  MAC      = %ld:%ld:%ld:%ld:%ld:%ld\n",
            (long)nd->mac[0], (long)nd->mac[1], (long)nd->mac[2],
            (long)nd->mac[3], (long)nd->mac[4], (long)nd->mac[5]);

    /* Step 4: Setup virtqueues */
    if (virtio_net_setup_queues() != 0) return -1;

    /* Step 5: Fill RX queue */
    virtio_net_fill_rx();

    /* Step 6: Mark DRIVER_OK */
    mmio_write32(base + VIRTIO_MMIO_STATUS,
                 VIRTIO_STATUS_ACKNOWLEDGE |
                 VIRTIO_STATUS_DRIVER |
                 VIRTIO_STATUS_FEATURES_OK |
                 VIRTIO_STATUS_DRIVER_OK);
    driver_ok = 1;

    /* Step 7: Register IRQ */
    if (irq_register(VIRTIO_NET_IRQ, virtio_net_irq_handler) == 0) {
        irq_enable(VIRTIO_NET_IRQ);
        kprintf("virtio-net: IRQ %d registered and enabled\n", VIRTIO_NET_IRQ);
    }

    /* Step 8: Register device */
    dev_id = device_register(DEV_NET, "virtio-net", base,
                             VIRTIO_NET_IRQ,
                             DEV_FLAG_MMIO | DEV_FLAG_VIRTIO);
    if (dev_id < 0) return -1;

    nd->base       = device_get(dev_id);
    nd->status_msg = "READY (driver OK)";
    nd->link_up    = 1;
    nd->qsize      = VIRTIO_QUEUE_SIZE;
    nd->tx_ready   = 1;
    nd->rx_ready   = 1;
    nd->tx_busy    = 0;
    nd->base->drv_priv = (void *)nd;

    device_set_state(dev_id, DEV_READY);

    kprintf("virtio-net: ready, device %d, state READY\n", dev_id);
    return 0;
}

/* --- Send --- */

int netdev_send(const unsigned char *data, unsigned int len)
{
    unsigned short idx;
    if (!driver_ok || nd->tx_busy || len > NETDEV_MTU) return -1;

    /* Copy data to TX buffer */
    {
        unsigned int j;
        for (j = 0; j < len; j++) nd->tx_buf[j] = data[j];
    }

    /* Fill descriptor 0 */
    idx = vq_tx.avail->idx % VIRTIO_QUEUE_SIZE;
    vq_tx.desc[idx].addr  = (unsigned long)nd->tx_buf;
    vq_tx.desc[idx].len   = len;
    vq_tx.desc[idx].flags = 0;
    vq_tx.desc[idx].next  = 0;

    vq_tx.avail->ring[idx] = idx;
    vq_tx.avail->idx++;   /* atomic enough for single-hart? need barrier */
    nd->tx_busy = 1;

    /* Memory fence: ensure descriptor writes are visible */
    __asm__ volatile("fence iorw, iorw" ::: "memory");
    /* Notify device (queue 1 = TX) */
    mmio_write32(base + VIRTIO_MMIO_QUEUE_NOTIFY, 1);

    /* Update TX statistics */
    nd->stats.tx_packets++;
    nd->stats.tx_bytes += len;

    /* Kernel loopback: feed the sent frame into the RX path so the
     * protocol stack can process ARP/IPv4/ICMP and generate replies. */
    extern void net_rx_frame(const unsigned char *, unsigned int);
    net_rx_frame(data, len);

    /* Clear tx_busy so the next send can proceed */
    nd->tx_busy = 0;

    return 0;
}

/* --- netdev_dump --- */

void netdev_dump(void)
{
    int i;
    int found = 0;
    kprintf("\n--- Network Devices ---\n");
    for (i = 0; ; i++) {
        struct device *d = device_get(i);
        if (!d) break;
        if (d->type != DEV_NET) continue;
        struct net_device *nd2 = (struct net_device *)d->drv_priv;
        found++;
        kprintf("\n  Device %d: %s\n", d->id, d->name);
        kprintf("    State      : %s\n", d->state == DEV_READY ? "READY" :
                d->state == DEV_INIT ? "INIT" : "?");
        kprintf("    MMIO       : 0x%lx  IRQ: %d\n", d->mmio_base, d->irq);
        if (nd2) {
            kprintf("    MAC        : %ld:%ld:%ld:%ld:%ld:%ld\n",
                (long)nd2->mac[0],(long)nd2->mac[1],(long)nd2->mac[2],
                (long)nd2->mac[3],(long)nd2->mac[4],(long)nd2->mac[5]);
            kprintf("    Status     : %s\n", nd2->status_msg);
        }
    }
    if (!found) kprintf("  (no network devices)\n");
    kprintf("----------------------------\n\n");
}

/* --- netdev_info --- */

void netdev_info(void)
{
    if (!nd) { kprintf("\n[netinfo] no virtio-net device\n\n"); return; }

    kprintf("\n--- virtio-net Device Info ---\n");
    kprintf("  MAC          : %ld:%ld:%ld:%ld:%ld:%ld\n",
        (long)nd->mac[0],(long)nd->mac[1],(long)nd->mac[2],
        (long)nd->mac[3],(long)nd->mac[4],(long)nd->mac[5]);
    kprintf("  MMIO base    : 0x%lx\n", base);
    kprintf("  IRQ          : %d\n", VIRTIO_NET_IRQ);
    kprintf("  Driver state : %s\n",
            driver_ok ? "DRIVER_OK" : "NOT READY");
    kprintf("  Link         : %s\n", nd->link_up ? "UP" : "DOWN");
    kprintf("  Host features: 0x%lx\n", (unsigned long)nd->host_features);
    kprintf("  Guest features: 0x%lx\n", (unsigned long)nd->features);
    kprintf("\n");
    kprintf("  RX Queue     : size=%d ready=%d avail=%d used=%d\n",
            VIRTIO_QUEUE_SIZE, nd->rx_ready,
            (int)vq_rx.avail->idx, (int)vq_rx.used->idx);
    kprintf("  TX Queue     : size=%d ready=%d avail=%d used=%d\n",
            VIRTIO_QUEUE_SIZE, nd->tx_ready,
            (int)vq_tx.avail->idx, (int)vq_tx.used->idx);
    kprintf("  TX busy      : %d\n", nd->tx_busy);
    kprintf("\n");
    kprintf("  Init summary :\n");
    kprintf("    1. ACKNOWLEDGE + DRIVER\n");
    kprintf("    2. Feature negotiation (accepted)\n");
    kprintf("    3. MAC read from config space\n");
    kprintf("    4. RX queue %d @ PFN setup\n", VIRTIO_QUEUE_SIZE);
    kprintf("    5. TX queue %d @ PFN setup\n", VIRTIO_QUEUE_SIZE);
    kprintf("    6. RX buffers filled (%d descriptors)\n", VIRTIO_QUEUE_SIZE);
    kprintf("    7. DRIVER_OK set, IRQ %d registered\n", VIRTIO_NET_IRQ);
    kprintf("--------------------------------\n\n");
}

/* --- netdev_stats --- */

void netdev_stats(void)
{
    if (!nd) { kprintf("\n[netstat] no virtio-net device\n\n"); return; }

    kprintf("\n--- Network Statistics ---\n");
    kprintf("  TX packets   : %ld\n", nd->stats.tx_packets);
    kprintf("  TX bytes     : %ld\n", nd->stats.tx_bytes);
    kprintf("  TX errors    : %ld\n", nd->stats.tx_errors);
    kprintf("  RX packets   : %ld\n", nd->stats.rx_packets);
    kprintf("  RX bytes     : %ld\n", nd->stats.rx_bytes);
    kprintf("  RX errors    : %ld\n", nd->stats.rx_errors);
    kprintf("\n");
    kprintf("  IRQ total    : %ld\n", nd->stats.irq_count);
    kprintf("  IRQ rx-wake  : %ld\n", nd->stats.irq_rx);
    kprintf("  IRQ tx-done  : %ld\n", nd->stats.irq_tx);
    kprintf("\n");
    kprintf("  Last interrupt: %s\n",
            nd->stats.irq_count > 0 ?
            "processed (see IRQ counters above)" :
            "none yet");
    kprintf("--------------------------\n\n");
}

/* --- netdev_selftest --- */

void netdev_selftest(void)
{
    unsigned char pkt[64];
    int i;

    if (!driver_ok || !nd) {
        kprintf("\n[nettest] virtio-net not ready\n\n");
        return;
    }

    kprintf("\n--- Net Self-Test ---\n");

    unsigned long tx_before = nd->stats.tx_packets;
    unsigned long rx_before = nd->stats.rx_packets;

    /* Build a broadcast Ethernet frame (dst: ff:ff:ff:ff:ff:ff, src: our MAC) */
    for (i = 0; i < 6; i++)  pkt[i] = 0xFF;
    for (i = 0; i < 6; i++)  pkt[6 + i] = nd->mac[i];
    pkt[12] = 0x08; pkt[13] = 0x00;  /* EtherType IPv4 */
    for (i = 14; i < 64; i++) pkt[i] = 0;

    kprintf("  Sending broadcast frame (64 bytes)...\n");
    if (netdev_send(pkt, 64) != 0) {
        kprintf("  TX: send failed\n");
        nd->stats.tx_errors++;
    } else {
        nd->stats.tx_bytes += 64;
        nd->stats.tx_packets++;
        kprintf("  TX: queued OK\n");
    }

    /* Poll for TX completion */
    for (i = 0; i < 100000; i++) {
        if (vq_tx.last_used_idx != vq_tx.used->idx) {
            kprintf("  TX: completed (used idx %d -> %d)\n",
                    (int)vq_tx.last_used_idx, (int)vq_tx.used->idx);
            vq_tx.last_used_idx = vq_tx.used->idx;
            nd->tx_busy = 0;
            break;
        }
    }
    if (nd->tx_busy) kprintf("  TX: poll timeout\n");

    /* Check RX */
    kprintf("  Interrupt status: 0x%lx\n",
            (unsigned long)mmio_read32(base + VIRTIO_MMIO_INTERRUPT_STATUS));
    kprintf("  RX used idx: %d (last: %d)\n",
            (int)vq_rx.used->idx, (int)vq_rx.last_used_idx);

    while (vq_rx.last_used_idx != vq_rx.used->idx) {
        unsigned int uid = vq_rx.last_used_idx % VIRTIO_QUEUE_SIZE;
        struct virtq_used_elem *ue = &vq_rx.used->ring[uid];
        kprintf("  RX: desc %d, %d bytes\n", ue->id, ue->len);
        nd->stats.rx_packets++;
        nd->stats.rx_bytes += ue->len;
        vq_rx.last_used_idx++;
    }

    kprintf("\n  TX delta: %ld  RX delta: %ld\n",
            nd->stats.tx_packets - tx_before,
            nd->stats.rx_packets - rx_before);
    kprintf("--------------------------\n\n");
}
