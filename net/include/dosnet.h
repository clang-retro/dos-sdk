/* dosnet.h - the DOS network library: lwIP over a packet driver, with
 * BSD sockets (<sys/socket.h>), poll and select, and name lookup
 * (<netdb.h>). Link with -lsocket.
 *
 * The first socket call starts the network: dosnet_init. A program can
 * also call it itself, to give a message when there is no network.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#ifndef _DOSNET_H_
#define _DOSNET_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The reasons dosnet_init fails, in dosnet_error. */
#define DOSNET_OK 0
#define DOSNET_NO_DRIVER 1  /* no packet driver at 0x60 to 0x80 */
#define DOSNET_NO_ADDRESS 2 /* DHCP gave no address in time */
#define DOSNET_BAD_CONFIG 3 /* WATTCP.CFG has a value that is not correct */

/* Finds the packet driver, reads the configuration and gets an address
 * (from the configuration or with DHCP). Gives 0, or -1 and sets
 * dosnet_error. A second call gives the result of the first. */
int dosnet_init(void);

/* The reason of the last failure of dosnet_init. */
extern int dosnet_error;

/* Gives the network the time to process the frames that came in and its
 * timers. The library calls it while a socket call waits; a program that
 * does not call the socket functions for a long time calls it. */
void dosnet_poll(void);

/* The IPv4 address, the netmask and the gateway, in network order, or 0
 * before dosnet_init. */
uint32_t dosnet_ipaddr(void);
uint32_t dosnet_netmask(void);
uint32_t dosnet_gateway(void);

/* Lets other threads and the DPMI host run while a call waits. */
void dosnet_idle(void);

/* When not NULL, dosnet_init calls it for each key of WATTCP.CFG that the
 * library does not use. NAME is in upper case. */
extern void (*dosnet_config_hook)(char *name, char *value);

#ifdef __cplusplus
}
#endif

#endif
