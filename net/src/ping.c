/* ping.c - ICMP echo for the WATTCP API: _ping and _chk_ping (<tcp.h>).
 * A raw lwIP pcb sends echo requests and takes the replies that have our
 * identifier. Other ICMP messages go on to lwIP.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "lwip/def.h"
#include "lwip/inet_chksum.h"
#include "lwip/ip.h"
#include "lwip/pbuf.h"
#include "lwip/prot/icmp.h"
#include "lwip/raw.h"

#include <dosnet.h>
#include <stdint.h>
#include <string.h>

#include "dosnet-local.h"

/* The BIOS tick count of the WATTCP API (wattcp.c). */
uint32_t __watt_ticks(void);

#define PING_ID 0x5754 /* "WT" */
#define PING_SLOTS 4

/* The last reply from each of a few hosts. */
static struct {
  uint32_t host;  /* host order; 0: free */
  uint32_t count; /* the count of the request */
  uint32_t ticks; /* the time from the request to the reply */
} replies[PING_SLOTS];
static unsigned next_slot;
static struct raw_pcb *ping_pcb;

/* Keeps an echo reply with our identifier; gives the other packets to
 * lwIP (0). */
static u8_t ping_recv(void *arg, struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *addr) {
  (void)arg;
  (void)pcb;
  struct icmp_echo_hdr h;
  uint32_t sent;
  u16_t hl = (u16_t)(IPH_HL_BYTES((struct ip_hdr *)p->payload));
  if (p->tot_len < hl + sizeof(h) + sizeof(sent) ||
      pbuf_copy_partial(p, &h, sizeof(h), hl) != sizeof(h) || h.type != ICMP_ER ||
      h.id != PP_HTONS(PING_ID))
    return 0;
  pbuf_copy_partial(p, &sent, sizeof(sent), (u16_t)(hl + sizeof(h)));
  uint32_t host = lwip_ntohl(ip_2_ip4(addr)->addr);
  unsigned i;
  for (i = 0; i < PING_SLOTS && replies[i].host != host; i++) {
  }
  if (i == PING_SLOTS) i = next_slot++ % PING_SLOTS;
  replies[i].host = host;
  replies[i].count = lwip_ntohs(h.seqno);
  replies[i].ticks = __watt_ticks() - sent;
  pbuf_free(p);
  return 1;
}

/* Sends an ICMP echo request to HOST (host order) with the number
 * COUNTNUM. Gives 1, or 0 when it cannot send. */
int _ping(uint32_t host, uint32_t countnum) {
  __dosnet_ensure();
  if (!ping_pcb) {
    ping_pcb = raw_new(IP_PROTO_ICMP);
    if (!ping_pcb) return 0;
    raw_recv(ping_pcb, ping_recv, NULL);
    raw_bind(ping_pcb, IP_ADDR_ANY);
  }
  uint32_t now = __watt_ticks();
  struct pbuf *p = pbuf_alloc(PBUF_IP, sizeof(struct icmp_echo_hdr) + sizeof(now), PBUF_RAM);
  if (!p) return 0;
  struct icmp_echo_hdr *h = p->payload;
  h->type = ICMP_ECHO;
  h->code = 0;
  h->chksum = 0;
  h->id = PP_HTONS(PING_ID);
  h->seqno = lwip_htons((u16_t)countnum);
  memcpy(h + 1, &now, sizeof(now));
  h->chksum = inet_chksum(h, p->len);
  ip_addr_t to;
  ip_addr_set_ip4_u32(&to, lwip_htonl(host));
  err_t e = raw_sendto(ping_pcb, p, &to);
  pbuf_free(p);
  dosnet_poll();
  return e == ERR_OK;
}

/* Gives the time in ticks from the request to the reply of HOST, and the
 * number of the request in *PTR; or 0xffffffff when no reply came. */
uint32_t _chk_ping(uint32_t host, uint32_t *ptr) {
  dosnet_poll();
  for (unsigned i = 0; i < PING_SLOTS; i++) {
    if (replies[i].host == host) {
      replies[i].host = 0;
      if (ptr) *ptr = replies[i].count;
      return replies[i].ticks;
    }
  }
  return 0xffffffffUL;
}
