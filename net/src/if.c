/* if.c - the names of the interfaces: "lo0" (index 1), the loopback,
 * and "pk0" (index 2), the packet driver.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include <errno.h>
#include <net/if.h>
#include <stdlib.h>
#include <string.h>

static const char *const if_names[] = {"lo0", "pk0"};

/* Gives the index of the interface NAME, or 0. */
unsigned int if_nametoindex(const char *name) {
  for (unsigned i = 0; i < 2; i++)
    if (!strcmp(name, if_names[i])) return i + 1;
  return 0;
}

/* Writes the name of interface INDEX to NAME; gives NAME, or NULL. */
char *if_indextoname(unsigned int index, char *name) {
  if (index < 1 || index > 2) {
    errno = ENXIO;
    return NULL;
  }
  strcpy(name, if_names[index - 1]);
  return name;
}

/* Gives the list of the interfaces, which ends with index 0. */
struct if_nameindex *if_nameindex(void) {
  struct if_nameindex *p = malloc(3 * sizeof(*p));
  if (!p) {
    errno = ENOBUFS;
    return NULL;
  }
  for (unsigned i = 0; i < 2; i++) {
    p[i].if_index = i + 1;
    p[i].if_name = (char *)if_names[i];
  }
  p[2].if_index = 0;
  p[2].if_name = NULL;
  return p;
}

void if_freenameindex(struct if_nameindex *ptr) { free(ptr); }
