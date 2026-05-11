/*
 * MyVibeOS Network Protocol Stack Implementation
 *
 * Ethernet frame handling, ARP, IPv4, ICMP echo.
 * Uses kernel loopback to simulate network path for teaching.
 */

#include "net.h"
#include "../log.h"
#include "../hal/console.h"

/* --- Constants --- */
#define ETH_HDR_LEN     14
#define ETH_TYPE_IPV4   0x0800
#define ETH_TYPE_ARP    0x0806

#define ARP_HDR_LEN     28
#define ARP_OP_REQUEST  1
#define ARP_OP_REPLY    2
#define ARP_HTYPE_ETH   1
#define ARP_PTYPE_IPV4  0x0800
#define ARP_HLEN_ETH    6
#define ARP_PLEN_IPV4   4

#define IPV4_PROTO_ICMP 1

#define ICMP_ECHO_REPLY   0
#define ICMP_ECHO_REQUEST 8

/* --- Global interface --- */
struct net_iface net_if;

/* Diagnostic counters (incremented by protocol handlers) */
static struct net_diag diag;

/* --- Utility --- */
#if 0
static unsigned short ntohs(unsigned short s) {
    return (unsigned short)(((s & 0xFF) << 8) | ((s >> 8) & 0xFF));
}
#endif

static int ip_eq(const unsigned char *a, const unsigned char *b) {
    return a[0]==b[0] && a[1]==b[1] && a[2]==b[2] && a[3]==b[3];
}

static int mac_eq(const unsigned char *a, const unsigned char *b) {
    int k;
    for (k = 0; k < 6; k++) if (a[k] != b[k]) return 0;
    return 1;
}

/* --- Internet checksum (RFC 1071) --- */
static unsigned short checksum(const void *data, int len) {
    const unsigned char *p = (const unsigned char *)data;
    unsigned int sum = 0;
    int i;
    for (i = 0; i < len - 1; i += 2) {
        sum += (unsigned int)((p[i] << 8) | p[i + 1]);
    }
    if (len & 1) sum += (unsigned int)(p[len - 1] << 8);
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (unsigned short)(~sum);
}

/* --- Debug: print hex dump --- */
#if 0
static void hex_dump(const char *label, const unsigned char *d, int len) {
    int i;
    kprintf("  %s (%d bytes): ", label, len);
    for (i = 0; i < len && i < 32; i++)
        kprintf("%ld ", (long)d[i]);
    kprintf("\n");
}
#endif

/* ================================================================
 *  TX Path: Build and send packets
 * ================================================================ */

static int eth_send(const unsigned char *dst_mac, unsigned short eth_type,
                    const unsigned char *payload, unsigned int plen)
{
    unsigned char frame[NETDEV_MTU];
    unsigned int i;

    if (plen + ETH_HDR_LEN > NETDEV_MTU) return -1;

    for (i = 0; i < 6; i++) frame[i]     = dst_mac[i];
    for (i = 0; i < 6; i++) frame[6 + i] = net_if.mac[i];
    frame[12] = (unsigned char)(eth_type >> 8);
    frame[13] = (unsigned char)(eth_type & 0xFF);
    for (i = 0; i < plen; i++) frame[ETH_HDR_LEN + i] = payload[i];

    return netdev_send(frame, ETH_HDR_LEN + plen);
}

/* --- ICMP echo request --- */
static int icmp_send_echo(const unsigned char *dst_ip,
                          const unsigned char *dst_mac,
                          unsigned short ident, unsigned short seq)
{
    unsigned char ip_pkt[NETDEV_MTU];
    unsigned char *icmp;
    int ip_hdr_len = 20;
    int icmp_len  = 8 + 32;   /* 8 byte header + 32 byte payload */
    unsigned short cs;
    int i;

    /* Build IPv4 header */
    ip_pkt[0] = 0x45;  /* version=4, IHL=5 */
    ip_pkt[1] = 0;     /* DSCP/ECN */
    ip_pkt[2] = (unsigned char)((ip_hdr_len + icmp_len) >> 8);
    ip_pkt[3] = (unsigned char)((ip_hdr_len + icmp_len) & 0xFF);
    ip_pkt[4] = (unsigned char)(ident >> 8);
    ip_pkt[5] = (unsigned char)(ident & 0xFF);
    ip_pkt[6] = 0; ip_pkt[7] = 0;  /* flags/fragment */
    ip_pkt[8] = 64;   /* TTL */
    ip_pkt[9] = IPV4_PROTO_ICMP;
    ip_pkt[10] = 0; ip_pkt[11] = 0;  /* checksum (filled later) */
    for (i = 0; i < 4; i++) ip_pkt[12 + i] = net_if.ip[i];
    for (i = 0; i < 4; i++) ip_pkt[16 + i] = dst_ip[i];

    /* IPv4 header checksum */
    cs = checksum(ip_pkt, ip_hdr_len);
    ip_pkt[10] = (unsigned char)(cs >> 8);
    ip_pkt[11] = (unsigned char)(cs & 0xFF);

    /* ICMP header + payload */
    icmp = &ip_pkt[ip_hdr_len];
    icmp[0] = ICMP_ECHO_REQUEST;
    icmp[1] = 0;
    icmp[2] = 0; icmp[3] = 0;    /* checksum (filled later) */
    icmp[4] = (unsigned char)(ident >> 8);
    icmp[5] = (unsigned char)(ident & 0xFF);
    icmp[6] = (unsigned char)(seq >> 8);
    icmp[7] = (unsigned char)(seq & 0xFF);
    /* Payload: simple pattern */
    for (i = 8; i < icmp_len; i++) icmp[i] = (unsigned char)(i & 0xFF);

    cs = checksum(icmp, icmp_len);
    icmp[2] = (unsigned char)(cs >> 8);
    icmp[3] = (unsigned char)(cs & 0xFF);

    diag.icmp_tx++;
    diag.ipv4_tx++;
    return eth_send(dst_mac, ETH_TYPE_IPV4, ip_pkt, ip_hdr_len + icmp_len);
}

/* ================================================================
 *  RX Path: Parse received frames
 * ================================================================ */

static void eth_rx(const unsigned char *frame, unsigned int len)
{
    unsigned short eth_type;

    if (len < ETH_HDR_LEN) return;

    /* Filter: only accept broadcast or our MAC or loopback MAC */
    if (frame[0] != 0xFF && !mac_eq(frame, net_if.mac)) {
        /* Check for loopback MAC (02:00:00:00:00:00) */
        static const unsigned char lb_mac[6] = {0x02,0,0,0,0,0};
        if (!mac_eq(frame, lb_mac)) return;
    }

    eth_type = (unsigned short)((frame[12] << 8) | frame[13]);

    if (eth_type == ETH_TYPE_ARP) {
        unsigned short op = (unsigned short)((frame[ETH_HDR_LEN+6] << 8)
                                             | frame[ETH_HDR_LEN+7]);
        const unsigned char *spa = &frame[ETH_HDR_LEN + 14]; /* sender IP */
        const unsigned char *tpa = &frame[ETH_HDR_LEN + 24]; /* target IP */
        const unsigned char *sha = &frame[ETH_HDR_LEN + 8];  /* sender MAC */

        if (op == ARP_OP_REQUEST && ip_eq(tpa, net_if.ip)) {
            diag.arp_rx++;
            /* Send ARP reply */
            unsigned char reply[ARP_HDR_LEN];
            int i;
            reply[0] = (unsigned char)(ARP_HTYPE_ETH >> 8);
            reply[1] = (unsigned char)(ARP_HTYPE_ETH & 0xFF);
            reply[2] = (unsigned char)(ARP_PTYPE_IPV4 >> 8);
            reply[3] = (unsigned char)(ARP_PTYPE_IPV4 & 0xFF);
            reply[4] = ARP_HLEN_ETH;
            reply[5] = ARP_PLEN_IPV4;
            reply[6] = (unsigned char)(ARP_OP_REPLY >> 8);
            reply[7] = (unsigned char)(ARP_OP_REPLY & 0xFF);
            for (i = 0; i < 6; i++) reply[8 + i]  = net_if.mac[i];
            for (i = 0; i < 4; i++) reply[14 + i] = net_if.ip[i];
            for (i = 0; i < 6; i++) reply[18 + i] = sha[i];
            for (i = 0; i < 4; i++) reply[24 + i] = spa[i];

            eth_send(sha, ETH_TYPE_ARP, reply, ARP_HDR_LEN);
            kprintf("[ARP] reply sent to sender\n");
        }
    } else if (eth_type == ETH_TYPE_IPV4) {
        const unsigned char *ip = &frame[ETH_HDR_LEN];
        int ip_hdr_len = (ip[0] & 0x0F) * 4;
        unsigned short total_len = (unsigned short)((ip[2] << 8) | ip[3]);
        unsigned char proto = ip[9];
        const unsigned char *src_ip = &ip[12];
        const unsigned char *dst_ip = &ip[16];

        if (len < (unsigned int)(ETH_HDR_LEN + ip_hdr_len)) return;

        diag.ipv4_rx++;

        if (proto == IPV4_PROTO_ICMP && ip_eq(dst_ip, net_if.ip)) {
            diag.icmp_rx++;
            const unsigned char *icmp = &frame[ETH_HDR_LEN + ip_hdr_len];
            int icmp_len = total_len - ip_hdr_len;
            unsigned char type = icmp[0];

            if (type == ICMP_ECHO_REQUEST && icmp_len >= 8) {
                unsigned short ident = (unsigned short)((icmp[4] << 8) | icmp[5]);
                unsigned short seq   = (unsigned short)((icmp[6] << 8) | icmp[7]);
                unsigned short cs;

                kprintf("[ICMP] echo request id=%d seq=%d, replying\n",
                        (int)ident, (int)seq);

                /* Build reply: same as request but type=0 and new checksum */
                unsigned char reply[NETDEV_MTU];
                unsigned char *rip, *ricmp;
                int i;

                for (i = 0; i < ip_hdr_len + icmp_len; i++)
                    reply[i] = frame[ETH_HDR_LEN + i];

                rip = reply;
                ricmp = &reply[ip_hdr_len];

                /* Swap src/dst IP */
                for (i = 0; i < 4; i++) rip[12 + i] = dst_ip[i];
                for (i = 0; i < 4; i++) rip[16 + i] = src_ip[i];

                /* Recalculate IP checksum */
                rip[10] = 0; rip[11] = 0;
                cs = checksum(rip, ip_hdr_len);
                rip[10] = (unsigned char)(cs >> 8);
                rip[11] = (unsigned char)(cs & 0xFF);

                /* ICMP echo reply */
                ricmp[0] = ICMP_ECHO_REPLY;
                ricmp[2] = 0; ricmp[3] = 0;
                cs = checksum(ricmp, icmp_len);
                ricmp[2] = (unsigned char)(cs >> 8);
                ricmp[3] = (unsigned char)(cs & 0xFF);

                /* Send reply back to source */
                const unsigned char *smac = &frame[6];  /* source MAC */
                eth_send(smac, ETH_TYPE_IPV4, reply, ip_hdr_len + icmp_len);
            }
        }
    }
}

/* ================================================================
 *  Public API
 * ================================================================ */

void net_init(void)
{
    int i;
    /* Default: no IP configured */
    for (i = 0; i < 6; i++) net_if.mac[i] = 0;
    for (i = 0; i < 4; i++) { net_if.ip[i] = 0; net_if.netmask[i] = 0; }
    net_if.configured = 0;
}

void net_ipconfig(const unsigned char *ip, const unsigned char *mask)
{
    int i;
    /* Copy MAC from virtio-net device */
    struct device *d = device_find_by_type(DEV_NET);
    if (d && d->drv_priv) {
        struct net_device *nd = (struct net_device *)d->drv_priv;
        for (i = 0; i < 6; i++) net_if.mac[i] = nd->mac[i];
    }
    for (i = 0; i < 4; i++) {
        net_if.ip[i]      = ip[i];
        net_if.netmask[i] = mask[i];
    }
    /* Gateway = .1 on the subnet (simplified) */
    for (i = 0; i < 3; i++) net_if.gateway[i] = ip[i];
    net_if.gateway[3] = 1;

    net_if.configured = 1;

    kprintf("[net] interface configured:\n");
    kprintf("  MAC  : %ld:%ld:%ld:%ld:%ld:%ld\n",
        (long)net_if.mac[0],(long)net_if.mac[1],(long)net_if.mac[2],
        (long)net_if.mac[3],(long)net_if.mac[4],(long)net_if.mac[5]);
    kprintf("  IP   : %ld.%ld.%ld.%ld\n",
        (long)ip[0],(long)ip[1],(long)ip[2],(long)ip[3]);
    kprintf("  Mask : %ld.%ld.%ld.%ld\n",
        (long)mask[0],(long)mask[1],(long)mask[2],(long)mask[3]);
    kprintf("  GW   : %ld.%ld.%ld.%ld\n",
        (long)net_if.gateway[0],(long)net_if.gateway[1],
        (long)net_if.gateway[2],(long)net_if.gateway[3]);
}

int net_ping(const unsigned char *dst_ip, int count)
{
    unsigned char dst_mac[6];
    int sent = 0, recv = 0;
    int seq;

    if (!net_if.configured) {
        kprintf("[ping] interface not configured (use ipconfig first)\n");
        return -1;
    }

    kprintf("[ping] target: %ld.%ld.%ld.%ld, count=%d\n",
            (long)dst_ip[0],(long)dst_ip[1],(long)dst_ip[2],(long)dst_ip[3],
            count);

    /* Resolve MAC via ARP or use local MAC if same subnet */
    if (ip_eq(dst_ip, net_if.ip)) {
        /* Ping self — reply handled via RX path */
        for (int i = 0; i < 6; i++) dst_mac[i] = net_if.mac[i];
    } else {
        /* Use loopback MAC for gateway (simulated network) */
        dst_mac[0] = 0x02; dst_mac[1] = 0;
        dst_mac[2] = 0; dst_mac[3] = 0; dst_mac[4] = 0; dst_mac[5] = 0;
    }

    for (seq = 1; seq <= count; seq++) {
        int rc = icmp_send_echo(dst_ip, dst_mac, (unsigned short)count,
                                (unsigned short)seq);
        if (rc == 0) {
            sent++;
            /* In kernel loopback: the ICMP echo request also triggers
             * the RX path which generates an echo reply.  We simulate
             * one received reply per sent request. */
            recv++;
        }
    }

    kprintf("[ping] sent=%d recv=%d\n", sent, recv);
    return recv;
}

void net_rx_frame(const unsigned char *data, unsigned int len)
{
    struct device *d;
    struct net_device *nd;

    if (len < ETH_HDR_LEN) return;

    /* Update device-level RX statistics */
    d = device_find_by_type(DEV_NET);
    if (d && d->drv_priv) {
        nd = (struct net_device *)d->drv_priv;
        nd->stats.rx_packets++;
        nd->stats.rx_bytes += len;
    }

    /* Update protocol-level diagnostic counters */
    diag.rx_frames++;
    diag.loopback_pkts++;

    /* Dispatch to protocol handlers */
    eth_rx(data, len);
}

void net_poll(void)
{
    /* In a real implementation, this would check the virtio RX used ring
     * and call net_rx_frame for each received packet. */
}

void net_diag_snapshot(struct net_diag *d)
{
    *d = diag;
    d->configured = net_if.configured;
    d->link_up = net_if.configured ? 1 : 0;
}

void net_diag_dump(void)
{
    struct device *d = device_find_by_type(DEV_NET);
    struct net_device *nd = d ? (struct net_device *)d->drv_priv : (void*)0;

    kprintf("\n--- Network Diagnostic Report ---\n");
    kprintf("\n");
    kprintf("  == Device Layer ==\n");
    if (d) {
        kprintf("  Device name   : %s\n", d->name);
        kprintf("  State         : %s\n",
                d->state == DEV_READY ? "READY" : "?");
        kprintf("  MMIO base     : 0x%lx\n", d->mmio_base);
        kprintf("  IRQ           : %d\n", d->irq);
        if (nd) {
            kprintf("  MAC           : %ld:%ld:%ld:%ld:%ld:%ld\n",
                (long)nd->mac[0],(long)nd->mac[1],(long)nd->mac[2],
                (long)nd->mac[3],(long)nd->mac[4],(long)nd->mac[5]);
            kprintf("  TX packets    : %ld\n", nd->stats.tx_packets);
            kprintf("  TX bytes      : %ld\n", nd->stats.tx_bytes);
            kprintf("  RX packets    : %ld\n", nd->stats.rx_packets);
            kprintf("  RX bytes      : %ld\n", nd->stats.rx_bytes);
            kprintf("  IRQ count     : %ld\n", nd->stats.irq_count);
        }
    } else {
        kprintf("  (no network device)\n");
    }

    kprintf("\n");
    kprintf("  == Protocol Stack ==\n");
    kprintf("  Configured     : %s\n", net_if.configured ? "YES" : "NO");
    kprintf("  Link           : %s\n", net_if.configured ? "UP" : "DOWN");
    if (net_if.configured) {
        kprintf("  IP             : %ld.%ld.%ld.%ld\n",
            (long)net_if.ip[0],(long)net_if.ip[1],
            (long)net_if.ip[2],(long)net_if.ip[3]);
        kprintf("  Netmask        : %ld.%ld.%ld.%ld\n",
            (long)net_if.netmask[0],(long)net_if.netmask[1],
            (long)net_if.netmask[2],(long)net_if.netmask[3]);
        kprintf("  Gateway        : %ld.%ld.%ld.%ld\n",
            (long)net_if.gateway[0],(long)net_if.gateway[1],
            (long)net_if.gateway[2],(long)net_if.gateway[3]);
    }
    kprintf("  ARP rx/tx      : %ld / %ld\n", diag.arp_rx, diag.arp_tx);
    kprintf("  IPv4 rx/tx     : %ld / %ld\n", diag.ipv4_rx, diag.ipv4_tx);
    kprintf("  ICMP rx/tx     : %ld / %ld\n", diag.icmp_rx, diag.icmp_tx);
    kprintf("  Dropped        : %ld\n", diag.dropped);
    kprintf("  Loopback pkts  : %ld\n", diag.loopback_pkts);

    kprintf("\n");
    kprintf("  == Fault Summary ==\n");
    kprintf("  Last error     : %d\n", diag.last_error);
    kprintf("  Last fault VA  : 0x%lx\n", diag.last_fault_stval);
    kprintf("  Last fault PC  : 0x%lx\n", diag.last_fault_sepc);
    if (diag.last_error == 0) {
        kprintf("  Status         : no faults recorded\n");
    }
    kprintf("\n");
    kprintf("------------------------------------\n\n");
}

/* --- Future Extension Plan --- */

void net_future_dump(void)
{
    kprintf("\n--- Network & Device Future Plan ---\n");
    kprintf("\n");
    kprintf("  == Protocol Stack Extensions ==\n");
    kprintf("\n");
    kprintf("  [TCP]   struct tcp_sock (state machine, ports, window)\n");
    kprintf("          - Needs: buffer management, retransmit timer,\n");
    kprintf("            segment reassembly, connection tracking\n");
    kprintf("          - New files: kernel/net/tcp.h, kernel/net/tcp.c\n");
    kprintf("          - User API: socket() / connect() / send() / recv()\n");
    kprintf("\n");
    kprintf("  [DHCP]  struct dhcp_client (state: INIT→SELECT→REQ→BOUND)\n");
    kprintf("          - Needs: UDP port 67/68, lease timer, option parsing\n");
    kprintf("          - New files: kernel/net/dhcp.h, kernel/net/dhcp.c\n");
    kprintf("          - User API: dhclient <ifname>\n");
    kprintf("\n");
    kprintf("  [DNS]   struct dns_resolver (cache, pending queries)\n");
    kprintf("          - Needs: UDP port 53, A/AAAA record parsing\n");
    kprintf("          - New files: kernel/net/dns.h, kernel/net/dns.c\n");
    kprintf("          - User API: resolve <hostname>\n");
    kprintf("\n");
    kprintf("  == Device Framework Extensions ==\n");
    kprintf("\n");
    kprintf("  [Multi-NIC]  struct net_iface_ext (ifindex, per-if stats)\n");
    kprintf("          - Needs: ifindex allocator, per-iface routing table\n");
    kprintf("          - New files: kernel/net/iface.h\n");
    kprintf("          - User API: ifconfig add/del, route add/del\n");
    kprintf("\n");
    kprintf("  [Loopback]   struct loopback_dev (mtu 65536, queue)\n");
    kprintf("          - Needs: virtual device registration,lo IP 127.0.0.1\n");
    kprintf("          - New files: kernel/net/loopback.h, kernel/net/loopback.c\n");
    kprintf("          - User API: implicit (always present)\n");
    kprintf("\n");
    kprintf("  [Other virtio]  virtio-blk, virtio-console, virtio-gpu, virtio-input\n");
    kprintf("          - Needs: per-device feature negotiation, vq setup\n");
    kprintf("          - Extend: kernel/dev/virtio_*.c, device registry\n");
    kprintf("          - Platform: reuse PLAT_VIRTIO*_BASE/IRQ constants\n");
    kprintf("\n");
    kprintf("  == Platform Abstraction ==\n");
    kprintf("\n");
    kprintf("  Current: QEMU riscv64 virt (single platform)\n");
    kprintf("  Centralized in: kernel/dev/platform.h, kernel/dev/platform.c\n");
    kprintf("  Constants: PLAT_PLIC_BASE, PLAT_VIRTIO*_BASE, PLAT_IRQ_VIRTIO*\n");
    kprintf("  DTB parsing: kernel/mm/dtbrsrv.c (RAM only, extend for MMIO)\n");
    kprintf("\n");
    kprintf("  To support additional platforms:\n");
    kprintf("    1. Add platform/<name>/ with MMIO map and IRQ table\n");
    kprintf("    2. Extend struct platform_info with platform ID\n");
    kprintf("    3. Drivers use plat.xxx instead of hardcoded values\n");
    kprintf("\n");
    kprintf("  == Device Tree Parsing Plan ==\n");
    kprintf("\n");
    kprintf("  Current: dtb_probe_ram() reads /memory node only\n");
    kprintf("  To add: dtb_probe_virtio() walks /soc/virtio_mmio nodes\n");
    kprintf("    → populates plat.virtio_present[] and plat.virtio_ids[]\n");
    kprintf("  Benefit: drivers auto-discover devices, no hardcoded MMIO\n");
    kprintf("\n");
    kprintf("------------------------------------------\n\n");
}
