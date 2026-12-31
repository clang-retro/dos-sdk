/*
 * Constants that entry.S and the C code share.
 */
#ifndef MOUSE_ENTRY_H
#define MOUSE_ENTRY_H

/* Bytes in the driver stack. An event handler of the program runs on it
 * too, so it is larger than the driver needs. */
#define DRV_STACK_SIZE 1536

#endif
