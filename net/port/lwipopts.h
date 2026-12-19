/* lwipopts.h - the lwIP options of the DOS network library. One task, no
 * operating system: lwIP runs from the calls of the program (NO_SYS), and
 * the socket layer of the library (src/socket.c) is over the raw API.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#ifndef DOSNET_LWIPOPTS_H
#define DOSNET_LWIPOPTS_H

#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0

/* 32-bit DOS has memory for more connections and for IPv6. */
#if defined(__I86__)
#define DOSNET_SMALL 1
#else
#define DOSNET_SMALL 0
#endif

#define MEM_ALIGNMENT 2
#if DOSNET_SMALL
#define MEM_SIZE (12 * 1024)
#define PBUF_POOL_SIZE 12
#define MEMP_NUM_TCP_PCB 8
#define MEMP_NUM_TCP_PCB_LISTEN 4
#define MEMP_NUM_UDP_PCB 6
#define MEMP_NUM_TCP_SEG 24
#define TCP_WND (4 * TCP_MSS)
#define TCP_SND_BUF (4 * TCP_MSS)
#define LWIP_IPV6 0
#else
#define MEM_SIZE (256 * 1024)
#define PBUF_POOL_SIZE 64
#define MEMP_NUM_TCP_PCB 32
#define MEMP_NUM_TCP_PCB_LISTEN 16
#define MEMP_NUM_UDP_PCB 16
#define MEMP_NUM_TCP_SEG 128
#define TCP_WND (16 * TCP_MSS)
#define TCP_SND_BUF (16 * TCP_MSS)
#define LWIP_IPV6 1
#define LWIP_IPV6_DHCP6 0
#endif
#define TCP_SND_QUEUELEN ((4 * TCP_SND_BUF + TCP_MSS - 1) / TCP_MSS)
#define PBUF_POOL_BUFSIZE 1536

#define LWIP_IPV4 1
#define LWIP_ARP 1
#define LWIP_ETHERNET 1
#define LWIP_ICMP 1
#define LWIP_RAW 1
#define MEMP_NUM_RAW_PCB 2
#define LWIP_UDP 1
#define LWIP_TCP 1
#define TCP_MSS 1460
#define LWIP_DHCP 1
#define LWIP_DNS 1
#define DNS_MAX_SERVERS 2
#define LWIP_BROADCAST_PING 0
#define LWIP_NETIF_HOSTNAME 1
#define LWIP_NETIF_STATUS_CALLBACK 0
#define LWIP_NETIF_LINK_CALLBACK 0
#define SO_REUSE 1
#define LWIP_TCP_KEEPALIVE 1
#define LWIP_SO_RCVBUF 0
#define LWIP_STATS 0
#define LWIP_CHECKSUM_ON_COPY 0
#define LWIP_HAVE_LOOPIF 1
#define LWIP_NETIF_LOOPBACK 1
#define LWIP_LOOPBACK_MAX_PBUFS 16

#endif
