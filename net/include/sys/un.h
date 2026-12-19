/* sys/un.h - AF_UNIX addresses on DOS (the network library, -lsocket).
 * The library has AF_UNIX stream sockets in one program (socketpair).
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#ifndef _SYS_UN_H_
#define _SYS_UN_H_

#include <sys/socket.h>

struct sockaddr_un {
  sa_family_t sun_family;
  char sun_path[108];
};

#endif
