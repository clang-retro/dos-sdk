# DOS programs

A sysroot holds, for each memory model:

```
<sysroot>/include/                       picolibc headers
<sysroot>/include/c++/v1/                libc++ headers
<sysroot>/lib/<model>/crt0.obj           startup code
<sysroot>/lib/<model>/libc.a             picolibc with the DOS layer
<sysroot>/lib/<model>/libclang_rt.builtins.a
<sysroot>/lib/<model>/libc++.a           libc++
<sysroot>/lib/<model>/libc++abi.a        libc++abi
<sysroot>/include/windows.h              16-bit Windows API (win16-sdk)
<sysroot>/lib/win16/windows.lnk          Windows API imports
<sysroot>/lib/win16/windows300.lnk       ... for Windows 3.0
<sysroot>/lib/win16/windows200.lnk       ... for Windows 2.x
<sysroot>/lib/win16/windows100.lnk       ... for Windows 1.x
<sysroot>/lib/win16/<model>/             the same libraries for Windows,
                                         with libentry.obj for DLLs
```

The models are `tiny` (.COM programs), `small`, `medium`, `compact`,
`large` and `huge` (.EXE programs). Medium has far code (each source
file gets its own code segment, so code can exceed 64 KiB) and near data.
Compact has near code and far data: data pointers are 32-bit
segment:offset values, while small globals and the stack stay in the
64 KiB DGROUP, the heap is a 64 KiB segment of its own after the program,
and `size_t` stays 16 bits. Large has both far code and far data. Huge has
far code and huge data pointers, which address objects over 64 KiB:
`size_t` and `ptrdiff_t` are 32 bits, pointer arithmetic carries into the
segment, and the heap takes all free DOS memory.

[docs/memory-models.md](../memory-models.md) helps you choose a model
for your program, with the clang flags for common cases.

## Full-screen programs

For full-screen DOS programs, the C library has `<conio.h>`. The
toolchain package also has the graphics and text-mode libraries of
[clang-retro/consoleui](https://github.com/clang-retro/consoleui):
`<graphics.h>`, `<graph.h>` and `<fastgraf.h>` (`-lgraph`), PDCurses
(`-lcurses`), `<cwin.h>` (`-lcwin`), `<tui.h>` (`-ltui`), CXL and TCXL
(`-lcxl`) and Turbo Vision (`-ltvision`).
[docs/graphics-and-tui.md](../graphics-and-tui.md) describes `<conio.h>`
and has links to them.

## Networking

`-lsocket` gives BSD sockets over a packet driver, with lwIP. See
[Networking](../net/index.md).

## XMS and EMS memory

`<xms.h>` and `<ems.h>` give extended memory (XMS) and expanded memory
(EMS) to DOS programs. Refer to [XMS and EMS memory](memory.md).

## 16-bit Windows

`--target=i8086-pc-win16` makes Windows 1.x, 2.x and 3.x programs and DLLs
(NE executables) in the small, medium, compact and large models. Their
`<windows.h>`, the Windows API import lists and the script that builds the
Windows libraries into this sysroot are in
[clang-retro/win16-sdk](https://github.com/clang-retro/win16-sdk), with the
documentation and the tests. `scripts/build-sysroot.sh` runs that script
after the DOS libraries (see below).

The 32 and 64-bit Windows sysroots of the toolchain package (Win32s, NT
3.x to 11, 95/98/ME) are built by
[clang-retro/win32-sdk](https://github.com/clang-retro/win32-sdk).
