/*
 * MyVibeOS Network Device Abstraction
 *
 * Wraps struct device with network-specific operations,
 * statistics, and status reporting for virtio-net.
 */

#ifndef _NETDEV_H
#define _NETDEV_H

#include "device.h"

/* MAC address length */
#define NETDEV_MAC_LEN  6

/* Maximum Ethernet frame (including VLAN) */
#define NETDEV_MTU      1526

/* --- Network statistics --- */
struct net_stats {
    unsigned long tx_packets;     /* transmitted packets */
    unsigned long tx_bytes;       /* transmitted bytes */
    unsigned long tx_errors;      /* transmit errors */
    unsigned long rx_packets;     /* received packets */
    unsigned long rx_bytes;       /* received bytes */
    unsigned long rx_errors;      /* receive errors */
    unsigned long irq_count;      /* total interrupts */
    unsigned long irq_rx;         /* interrupts with RX data */
    unsigned long irq_tx;         /* interrupts with TX completions */
};

/* --- Virtqueue configuration (legacy interface) --- */
#define VIRTIO_QUEUE_SIZE  16

/* --- Network device object --- */
struct net_device {
    struct device  *base;
    unsigned char   mac[NETDEV_MAC_LEN];
    const char     *status_msg;
    unsigned int    features;
    unsigned int    host_features;
    int             link_up;

    /* Virtqueue info */
    int             qsize;
    int             rx_ready;
    int             tx_ready;

    /* Statistics */
    struct net_stats stats;

    /* TX buffer (one at a time, simplified) */
    unsigned char   tx_buf[NETDEV_MTU];
    int             tx_busy;

    /* RX buffer pool */
    unsigned char   rx_pool[8][NETDEV_MTU];
    int             rx_pool_idx;
};

/* --- Public API --- */

int  netdev_probe(void);
void netdev_dump(void);
void netdev_info(void);
void netdev_stats(void);

/* Send a raw Ethernet frame. Returns 0 on success, -1 on error. */
int  netdev_send(const unsigned char *data, unsigned int len);

/* Run a minimal TX/RX self-test. */
void netdev_selftest(void);

#endif /* _NETDEV_H */
