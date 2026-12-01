/* The default _graphgetmem and _graphfreemem of <graphics.h>. They are
 * in a file of their own, so that a program can define its own.
 *
 * Copyright (c) 2026 clang-retro contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "graphics.h"
#include <malloc.h>

/* Allocate __size bytes from the far heap. */
void __far *
_graphgetmem(unsigned size)
{
    return _fmalloc(size);
}

/* Free a block from _graphgetmem. */
void
_graphfreemem(void __far *ptr, unsigned size)
{
    (void)size;
    _ffree(ptr);
}
