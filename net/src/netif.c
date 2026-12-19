/* netif.c - the start of the network: the lwIP interface over the packet
 * driver, the configuration (WATTCP.CFG), DHCP, and the poll that moves
 * the frames from the driver into lwIP and runs its timers.
 *
 * The configuration file has the format of WATTCP.CFG, so that one file
 * serves the programs of this library and those of other DOS stacks. The
 * library reads the file that the environment variable WATTCP.CFG names
 * (a directory, or the file), else WATTCP.CFG in the current directory.
 * It reads these keys; it ignores the others:
 *
 *   my_ip = 10.0.2.15 | dhcp | bootp   (no file, or no my_ip: dhcp)
 *   netmask = 255.255.255.0
 *   gateway = 10.0.2.2
 *   nameserver = 10.0.2.3              (up to 2 lines)
 *   hostname = dosbox
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "dosnet-local.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#ifndef __I86__
int sched_yield(void);
#endif

#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/etharp.h"
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"

int dosnet_error;

static struct netif dosnet_if;
static int init_state; /* 0 not tried, 1 up, -1 failed */
static int lwip_up;    /* lwIP and its loopback interface are up */
static char cfg_hostname[32] = "dos";
void (*dosnet_config_hook)(char *name, char *value);
static uint8_t frame[PKT_SLOT_SIZE];
static int in_poll;

/* lwIP's clock: milliseconds, from the BIOS tick count at 0040:006C
 * (18.2 a second), which goes back to 0 at midnight. */
u32_t sys_now(void) {
  static u32_t last, base;
#ifdef __I86__
  u32_t ticks = *(volatile u32_t __far *)MK_FP(0x40, 0x6c);
#else
  u32_t ticks = *(volatile u32_t *)(uintptr_t)0x46c;
#endif
  if (ticks < last) base += 0x1800b0; /* the ticks of a day */
  last = ticks;
  /* 1 tick = 54.9254 ms = 3600 / 65543 s. */
  return (u32_t)(((uint64_t)(base + ticks) * 54925u) / 1000u);
}

/* Sends a frame: the pbuf chain, copied to the transmit buffer. */
static err_t link_output(struct netif *nif, struct pbuf *p) {
  (void)nif;
  static uint8_t tx[PKT_MAX_FRAME];
  if (p->tot_len > sizeof(tx)) return ERR_BUF;
  pbuf_copy_partial(p, tx, p->tot_len, 0);
  return pktdrv_send(tx, p->tot_len) == 0 ? ERR_OK : ERR_IF;
}

/* Sets up the lwIP interface: the Ethernet address of the driver. */
static err_t netif_setup(struct netif *nif) {
  nif->name[0] = 'p';
  nif->name[1] = 'k';
  nif->hwaddr_len = 6;
  memcpy(nif->hwaddr, pktdrv_mac(), 6);
  nif->mtu = 1500;
  nif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
  nif->output = etharp_output;
  nif->linkoutput = link_output;
#if LWIP_NETIF_HOSTNAME
  nif->hostname = cfg_hostname;
#endif
  return ERR_OK;
}

/* Starts lwIP and its loopback interface (127.0.0.1), once. The
 * loopback works without a packet driver. */
void __dosnet_start_lwip(void) {
  if (lwip_up) return;
  lwip_up = 1;
  lwip_init();
}

/* Moves the frames from the receive slots into lwIP and runs its timers. */
void dosnet_poll(void) {
  if (!lwip_up || in_poll) return;
  in_poll = 1;
  unsigned len;
  int n = 0;
  /* At most one round of the slots, so that a busy network does not keep
   * the caller here. */
  while (init_state == 1 && n++ < PKT_NSLOTS && (len = pktdrv_receive(frame)) != 0) {
    struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t)len, PBUF_POOL);
    if (!p) break;
    pbuf_take(p, frame, (u16_t)len);
    if (dosnet_if.input(p, &dosnet_if) != ERR_OK) pbuf_free(p);
  }
#if LWIP_NETIF_LOOPBACK
  netif_poll_all();
#endif
  sys_check_timeouts();
  in_poll = 0;
}

/* Gives time to TSRs, multitaskers or other threads while a call waits. */
void dosnet_idle(void) {
#ifdef __I86__
  /* INT 28h: DOS is idle, for TSRs; INT 2Fh 1680h: give the time slice
   * to a multitasker (Windows, OS/2, DOSBox). */
  union REGS r;
  int86(0x28, &r, &r);
  r.x.ax = 0x1680;
  int86(0x2f, &r, &r);
#else
  sched_yield();
#endif
}

/* Trims the spaces at the two ends of s, in place. */
static char *trim(char *s) {
  while (isspace((unsigned char)*s)) s++;
  char *e = s + strlen(s);
  while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
  return s;
}

/* Opens the configuration file, or gives NULL when there is none. */
static FILE *open_config(void) {
  const char *env = getenv("WATTCP.CFG");
  char path[128];
  if (env && *env) {
    size_t n = strlen(env);
    if (n + 12 < sizeof(path)) {
      FILE *f = fopen(env, "r");
      if (f) return f;
      snprintf(path, sizeof(path), "%s%sWATTCP.CFG", env,
               (env[n - 1] == '\\' || env[n - 1] == '/') ? "" : "\\");
      f = fopen(path, "r");
      if (f) return f;
    }
  }
  return fopen("WATTCP.CFG", "r");
}

/* Reads the configuration. Gives 0, or -1 for a value that is not
 * correct. Sets *use_dhcp and the addresses. */
static int read_config(int *use_dhcp, ip4_addr_t *ip, ip4_addr_t *mask, ip4_addr_t *gw) {
  *use_dhcp = 1;
  FILE *f = open_config();
  if (!f) return 0;
  char line[160];
  int ndns = 0, bad = 0;
  while (fgets(line, sizeof(line), f)) {
    char *s = trim(line);
    if (*s == '#' || *s == ';' || *s == 0) continue;
    char *eq = strchr(s, '=');
    if (!eq) continue;
    *eq = 0;
    char *key = trim(s), *val = trim(eq + 1);
    /* A comment after the value. */
    char *c = strpbrk(val, "#;");
    if (c) *c = 0;
    val = trim(val);
    for (char *k = key; *k; k++) *k = (char)tolower((unsigned char)*k);
    if (!strcmp(key, "my_ip")) {
      if (!strcasecmp(val, "dhcp") || !strcasecmp(val, "bootp"))
        *use_dhcp = 1;
      else if (ip4addr_aton(val, ip))
        *use_dhcp = 0;
      else
        bad = 1;
    } else if (!strcmp(key, "netmask")) {
      if (!ip4addr_aton(val, mask)) bad = 1;
    } else if (!strcmp(key, "gateway")) {
      if (!ip4addr_aton(val, gw)) bad = 1;
    } else if (!strcmp(key, "nameserver")) {
      ip_addr_t dns;
      if (ipaddr_aton(val, &dns)) {
        if (ndns < DNS_MAX_SERVERS) dns_setserver((u8_t)ndns++, &dns);
      } else {
        bad = 1;
      }
    } else if (!strcmp(key, "hostname")) {
      strncpy(cfg_hostname, val, sizeof(cfg_hostname) - 1);
    } else if (dosnet_config_hook) {
      /* Other keys go to the program, in upper case (WATTCP usr_init). */
      for (char *k = key; *k; k++) *k = (char)toupper((unsigned char)*k);
      dosnet_config_hook(key, val);
    }
  }
  fclose(f);
  return bad ? -1 : 0;
}

/* Releases the handle of the driver at exit: the driver must not call
 * the receiver of a program that has ended. */
static void close_at_exit(void) {
  if (init_state == 1) {
    dhcp_release_and_stop(&dosnet_if);
    netif_remove(&dosnet_if);
    pktdrv_close();
  }
  init_state = -1;
}

/* Starts the network (once) before the first socket call. */
void __dosnet_ensure(void) {
  if (!init_state) dosnet_init();
  __dosnet_start_lwip();
}

/* Finds the packet driver, reads WATTCP.CFG and gets an address. */
int dosnet_init(void) {
  if (init_state) return init_state == 1 ? 0 : -1;
  init_state = -1;
  __dosnet_start_lwip();
  int use_dhcp;
  ip4_addr_t ip, mask, gw;
  ip4_addr_set_zero(&ip);
  ip4_addr_set_zero(&mask);
  ip4_addr_set_zero(&gw);
  if (read_config(&use_dhcp, &ip, &mask, &gw) != 0) {
    dosnet_error = DOSNET_BAD_CONFIG;
    return -1;
  }
  if (pktdrv_open() != 0) {
    dosnet_error = DOSNET_NO_DRIVER;
    return -1;
  }
  init_state = 1;
  atexit(close_at_exit);
  if (use_dhcp) {
    ip4_addr_set_zero(&ip);
    ip4_addr_set_zero(&mask);
    ip4_addr_set_zero(&gw);
  }
  netif_add(&dosnet_if, &ip, &mask, &gw, NULL, netif_setup, ethernet_input);
  netif_set_default(&dosnet_if);
  netif_set_link_up(&dosnet_if);
  netif_set_up(&dosnet_if);
  if (use_dhcp) {
    dhcp_start(&dosnet_if);
    /* DHCP_TIMEOUT seconds (default 15) for an address. */
    const char *t = getenv("DHCP_TIMEOUT");
    u32_t limit = (t ? (u32_t)atoi(t) : 15u) * 1000u;
    u32_t start = sys_now();
    while (!dhcp_supplied_address(&dosnet_if)) {
      if (sys_now() - start > limit) {
        close_at_exit();
        dosnet_error = DOSNET_NO_ADDRESS;
        return -1;
      }
      dosnet_poll();
      dosnet_idle();
    }
  }
  dosnet_error = DOSNET_OK;
  return 0;
}

uint32_t dosnet_ipaddr(void) { return ip4_addr_get_u32(netif_ip4_addr(&dosnet_if)); }
uint32_t dosnet_netmask(void) { return ip4_addr_get_u32(netif_ip4_netmask(&dosnet_if)); }
uint32_t dosnet_gateway(void) { return ip4_addr_get_u32(netif_ip4_gw(&dosnet_if)); }
