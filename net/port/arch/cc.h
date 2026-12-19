/* cc.h - the compiler and platform definitions of lwIP for DOS
 * (i8086-pc-msdos and i386-pc-msdos).
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#ifndef DOSNET_ARCH_CC_H
#define DOSNET_ARCH_CC_H

#include <stdio.h>
#include <stdlib.h>

#define BYTE_ORDER LITTLE_ENDIAN

/* The C library has these; lwIP must not define them again. */
#define LWIP_NO_CTYPE_H 0
#define LWIP_TIMEVAL_PRIVATE 0
#include <sys/time.h>

/* The errno values of the C library. */
#define LWIP_PROVIDE_ERRNO 0
#define LWIP_ERRNO_STDINCLUDE 1

/* A far pointer of the 16-bit models is 32 bits, and ptrdiff_t is 16:
 * cast through uintptr_t, which holds a pointer of each model. */
#include <stdint.h>
#define LWIP_CONST_CAST(target_type, val) ((target_type)((uintptr_t)(val)))

#define LWIP_RAND() ((u32_t)rand())

#define LWIP_PLATFORM_DIAG(x) \
  do {                        \
    printf x;                 \
  } while (0)
#define LWIP_PLATFORM_ASSERT(x)                                          \
  do {                                                                   \
    printf("lwIP assertion \"%s\" failed: %s:%d\n", x, __FILE__, __LINE__); \
    abort();                                                             \
  } while (0)

#endif
