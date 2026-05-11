/*
 * MyVibeOS Minimal Network Protocol Stack
 *
 * Layers: Ethernet → ARP / IPv4 → ICMP
 * Uses a kernel loopback for TX/RX in the teaching configuration.
 */

#ifndef _NET_H
#define _NET_H

#include "../dev/netdev.h"

/* Network interface configuration */
struct net_iface {
    unsigned char  mac[6];
    unsigned char  ip[4];
    unsigned char  netmask[4];
    unsigned char  gateway[4];
    int            configured;
};

/* Public: current interface (single for now) */
extern struct net_iface net_if;

/* Protocol stack initialisation */
void net_init(void);

/* IP configuration */
void net_ipconfig(const unsigned char *ip, const unsigned char *mask);

/* ICMP ping: send count pings, results via kprintf/console */
int  net_ping(const unsigned char *dst_ip, int count);

/* Process a received Ethernet frame (called from RX path or loopback) */
void net_rx_frame(const unsigned char *data, unsigned int len);

/* Check and process any queued RX data */
void net_poll(void);

/* --- Diagnostic Interfaces --- */

/* Error codes for diagnostics */
#define NET_ERR_NONE        0
#define NET_ERR_TX_BUSY     1
#define NET_ERR_RX_OVERRUN  2
#define NET_ERR_NO_MAC      3
#define NET_ERR_BAD_FRAME   4
#define NET_ERR_NO_MEM      5

/* Protocol stack diagnostic state */
struct net_diag {
    int             configured;
    int             link_up;
    int             last_error;
    unsigned long   tx_frames;
    unsigned long   rx_frames;
    unsigned long   arp_rx;
    unsigned long   arp_tx;
    unsigned long   ipv4_rx;
    unsigned long   ipv4_tx;
    unsigned long   icmp_rx;
    unsigned long   icmp_tx;
    unsigned long   dropped;
    unsigned long   loopback_pkts;
    unsigned long   last_fault_stval;
    unsigned long   last_fault_sepc;
};

/* Get current diagnostic snapshot */
void net_diag_snapshot(struct net_diag *d);

/* Print full diagnostic report */
void net_diag_dump(void);

/* --- Future Extension Placeholders --- */

/* TCP connection state placeholder */
struct tcp_sock {
    int     state;          /* CLOSED/LISTEN/SYN_SENT/ESTABLISHED */
    int     local_port;
    int     remote_port;
    unsigned char remote_ip[4];
    /* ... window, seq, ack, buffers ... */
};

/* DHCP client placeholder */
struct dhcp_client {
    int     state;          /* INIT/SELECTING/REQUESTING/BOUND */
    unsigned char offered_ip[4];
    unsigned char server_ip[4];
    unsigned long lease_expires;
};

/* DNS resolver placeholder */
struct dns_resolver {
    unsigned char server_ip[4];
    int     pending_queries;
    /* ... cache entries ... */
};

/* Multi-NIC placeholder */
struct net_iface_ext {
    int     ifindex;
    char    name[16];
    /* ... per-interface stats ... */
};

/* Loopback device placeholder */
struct loopback_dev {
    int     enabled;
    unsigned long mtu;
    /* ... queue ... */
};

/* Protocol stack future plan */
void net_future_dump(void);

#endif /* _NET_H */
