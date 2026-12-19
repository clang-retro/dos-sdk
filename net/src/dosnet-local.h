/* dosnet-local.h - the parts of the DOS network library that its files
 * share.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#ifndef DOSNET_LOCAL_H
#define DOSNET_LOCAL_H

#include <dosnet.h>
#include <stdlib.h>
#ifdef __I86__
#include <i86.h>
#endif

#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include "lwip/pbuf.h"
#include "pktdrv.h"

/* Starts lwIP and the loopback interface, without the packet driver. */
void __dosnet_start_lwip(void);

/* netif.c: the network is up for sockets: dosnet_init was called (the
 * loopback works when it failed). */
void __dosnet_ensure(void);

#endif
