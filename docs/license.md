# License

Copyright (C) clang-retro contributors.

The clang-retro DOS SDK is free software under the Apache License v2.0
with LLVM Exceptions (`Apache-2.0 WITH LLVM-exception`), the license of
the LLVM Project. The full text is in [LICENSE](../LICENSE). If you
compile a program with the SDK and parts of the SDK go into the program,
the LLVM exception lets you distribute the program without the notices
that sections 4(a), 4(b) and 4(d) of the license ask for.

These parts come from other projects, or are meant to go back to one,
and keep their own licenses:

- The toolchain package has the libraries of clang-retro/consoleui in
  its DOS sysroot. They include PDCurses (public domain) and Turbo
  Vision (MIT license). The sysroot has their licenses in
  `share/consoleui/` and `share/tvision/COPYRIGHT`.
- `net/lwip` is lwIP (a git submodule), under its BSD license. The DOS
  sysroots have the license in `share/licenses/lwIP-license.txt`.
- `zoneinfo/` is data from the IANA time zone database, which is in the
  public domain. The DOS sysroots have it in `share/zoneinfo/`.
- `runtime/unwind-sjlj.c` is under Apache-2.0 WITH LLVM-exception, like
  LLVM's own unwinder, so it can go upstream.

Each contributor keeps the copyright in their own work and contributes
it under the same license; refer to [CONTRIBUTING.md](../CONTRIBUTING.md).

