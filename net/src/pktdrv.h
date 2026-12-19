/* pktdrv.h - the packet driver interface (FTP Software's Packet Driver
 * Specification, version 1.09), on both DOS targets. The library uses
 * one Ethernet (class 1) handle for all frame types.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#ifndef DOSNET_PKTDRV_H
#define DOSNET_PKTDRV_H

#include <stdint.h>

/* The block of DOS memory with the receiver (pktstub.S). */
#define PKT_BLK_HEAD 0x60
#define PKT_BLK_TAIL 0x62
#define PKT_BLK_LENS 0x64
#define PKT_BLK_DROPS 0x74
#define PKT_BLK_STUB_MAX 0x60
#define PKT_BLK_SLOTS 0x100
#define PKT_SLOT_SIZE 0x600
#define PKT_NSLOTS 8
#define PKT_BLK_TX (PKT_BLK_SLOTS + PKT_NSLOTS * PKT_SLOT_SIZE)
#define PKT_BLK_SIZE (PKT_BLK_TX + PKT_SLOT_SIZE)

/* The largest Ethernet frame, without the CRC. */
#define PKT_MAX_FRAME 1514

/* Finds the packet driver (the vector in the environment variable PKTINT,
 * or the first of 0x60 to 0x80 that has one), and opens a handle for all
 * Ethernet frames. Gives 0, or -1 if there is no driver or it refuses. */
int pktdrv_open(void);

/* Releases the handle. The library calls it at exit. */
void pktdrv_close(void);

/* The interrupt vector of the driver, or 0 when it is not open. */
int pktdrv_vector(void);

/* The Ethernet address of the interface (6 bytes). */
const uint8_t *pktdrv_mac(void);

/* Sends one frame of len bytes. Gives 0, or -1. */
int pktdrv_send(const void *frame, unsigned len);

/* Copies the oldest frame that came in to buf (PKT_SLOT_SIZE bytes), and
 * frees its slot. Gives its length, or 0 when no frame is waiting. */
unsigned pktdrv_receive(void *buf);

/* The count of frames the receiver dropped. */
unsigned pktdrv_drops(void);

#endif
