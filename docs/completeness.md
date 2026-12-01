# API completeness

This page gives the completeness of the DOS SDK. Completeness is the
percentage of a reference API that the `i8086-msdos` sysroot supplies.

**Completeness: 53%** (364 of 677 entries, small memory model, nightly
toolchain package of 2026-11-30).

## Reference API

The reference API is the C library that a DOS program of the late 1980s
and early 1990s used. It has three parts:

- The ISO C90 library (ISO/IEC 9899:1990, clause 7).
- The DOS library of Microsoft C 6.0.
- The DOS library of Borland C++ 3.1.

The file
[`scripts/completeness/reference.txt`](../scripts/completeness/reference.txt)
contains the reference API. Each entry is one header and one name, for
example `<dos.h>` and `int86`. The list contains functions and
function-like macros. It does not contain types, variables or constants.
When the two vendors put one name in different headers, the list has one
entry for each header. The list puts the entries into areas.

The Windows API is not in the reference. The `win16-sdk` and `win32-sdk`
repositories measure the Windows API.

## Method

The script
[`scripts/completeness/measure.py`](../scripts/completeness/measure.py)
does the measurement. For each entry, the script does these steps:

1. It compiles a C file that includes the header. If the header is not
   in the sysroot, the entry is "no header".
2. It compiles a C file that includes the header and takes the address
   of the name. If the name is a macro, the entry is present. If the
   compiler cannot find a declaration, the entry is "not declared".
3. It reads the LLVM IR of that C file. If the IR refers to an external
   symbol for the name, a library in the sysroot must define that
   symbol. The script uses `llvm-nm` on all libraries of the memory
   model. If no library defines the symbol, the entry is "no definition".
   An inline definition in the header is present.

An entry is present only when all of the steps pass. Each entry has the
same weight. The completeness of an area is the number of present
entries, divided by the number of entries in the area. The total uses
all of the entries. The script rounds each percentage down.

The script compiles with `-D__I86_NO_OVERLOADS`. Without this macro, the
far-pointer overloads of the near and far functions make the address of
a name such as `memcpy` ambiguous.

The script does not run the functions. A present entry can still have
bugs.

## Run the measurement

Get the toolchain package `clang-dos-linux-x86_64.tar.xz` and extract it.
Then run the script:

```sh
scripts/completeness/measure.py --toolchain clang-retro-linux-x86_64
scripts/completeness/measure.py --toolchain clang-retro-linux-x86_64 \
    --markdown --missing
```

The `--model` option selects the memory model of the libraries
(`small` is the default). The `--missing` option lists each entry that
is not present.

When the result changes, update this page and the line in
[`README.md`](../README.md).

## Result by area

| Area | Present | Total | Completeness |
| --- | ---: | ---: | ---: |
| ISO C90 library | 141 | 142 | 99% |
| DOS services (dos.h) | 29 | 91 | 31% |
| BIOS services (bios.h) | 0 | 14 | 0% |
| Console and I/O ports (conio.h) | 34 | 34 | 100% |
| Low-level file I/O (io.h, sys/stat.h, sys/timeb.h, sys/utime.h) | 15 | 40 | 37% |
| Directories and drives (direct.h, dir.h) | 0 | 20 | 0% |
| Processes (process.h) | 0 | 23 | 0% |
| Memory and heaps (malloc.h, alloc.h, mem.h, memory.h) | 22 | 88 | 25% |
| String, number and math extensions (string.h, stdlib.h, float.h, math.h, time.h, search.h) | 44 | 79 | 55% |
| Microsoft graphics (graph.h) | 0 | 65 | 0% |
| Borland graphics (graphics.h) | 79 | 81 | 97% |
| **All areas** | **364** | **677** | **53%** |

## Entries that are not present
### ISO C90 library

- `<stdio.h>`, not declared: `gets`

### DOS services (dos.h)

- `<dos.h>`, not declared: `_dos_allocmem`, `_dos_close`, `_dos_creat`, `_dos_creatnew`, `_dos_findfirst`, `_dos_findnext`, `_dos_freemem`, `_dos_getdate`, `_dos_getdiskfree`, `_dos_getdrive`, `_dos_getfileattr`, `_dos_getftime`, `_dos_gettime`, `_dos_open`, `_dos_read`, `_dos_setblock`, `_dos_setdate`, `_dos_setdrive`, `_dos_setfileattr`, `_dos_setftime`, `_dos_settime`, `_dos_write`, `_dosexterr`, `_harderr`, `_hardresume`, `_hardretn`, `bdos`, `absread`, `abswrite`, `allocmem`, `bdosptr`, `country`, `ctrlbrk`, `dosexterr`, `dostounix`, `freemem`, `geninterrupt`, `getcbrk`, `getdate`, `getdfree`, `getdta`, `getfat`, `getfatd`, `getpsp`, `gettime`, `getverify`, `harderr`, `hardresume`, `hardretn`, `intr`, `keep`, `parsfnm`, `randbrd`, `randbwr`, `setblock`, `setcbrk`, `setdate`, `setdta`, `settime`, `setverify`, `sleep`, `unixtodos`

### BIOS services (bios.h)

- `<bios.h>`, no header: `_bios_disk`, `_bios_equiplist`, `_bios_keybrd`, `_bios_memsize`, `_bios_printer`, `_bios_serialcom`, `_bios_timeofday`, `bioscom`, `biosdisk`, `biosequip`, `bioskey`, `biosmemory`, `biosprint`, `biostime`

### Low-level file I/O (io.h, sys/stat.h, sys/timeb.h, sys/utime.h)

- `<io.h>`, not declared: `chmod`, `chsize`, `eof`, `filelength`, `locking`, `mktemp`, `remove`, `rename`, `sopen`, `tell`, `umask`, `_chmod`, `_close`, `_creat`, `creatnew`, `creattemp`, `getftime`, `setftime`, `ioctl`, `lock`, `unlock`, `_open`, `_read`, `_write`
- `<sys/timeb.h>`, no definition: `ftime`

### Directories and drives (direct.h, dir.h)

- `<direct.h>`, no header: `chdir`, `getcwd`, `mkdir`, `rmdir`, `_getdrive`, `_chdrive`, `_getdcwd`
- `<dir.h>`, no header: `chdir`, `findfirst`, `findnext`, `fnmerge`, `fnsplit`, `getcurdir`, `getcwd`, `getdisk`, `mkdir`, `mktemp`, `rmdir`, `searchpath`, `setdisk`

### Processes (process.h)

- `<process.h>`, no header: `abort`, `execl`, `execle`, `execlp`, `execlpe`, `execv`, `execve`, `execvp`, `execvpe`, `exit`, `_exit`, `getpid`, `spawnl`, `spawnle`, `spawnlp`, `spawnlpe`, `spawnv`, `spawnve`, `spawnvp`, `spawnvpe`, `system`, `_cexit`, `_c_exit`

### Memory and heaps (malloc.h, alloc.h, mem.h, memory.h)

- `<malloc.h>`, not declared: `alloca`, `_expand`, `_fexpand`, `_fheapchk`, `_fheapmin`, `_fheapset`, `_fheapwalk`, `_freect`, `_heapchk`, `_heapmin`, `_heapset`, `_heapwalk`, `_memavl`, `_memmax`, `_nexpand`, `_nheapchk`, `_nheapmin`, `_nheapset`, `_nheapwalk`, `stackavail`, `_bcalloc`, `_bexpand`, `_bfree`, `_bfreeseg`, `_bheapchk`, `_bheapmin`, `_bheapseg`, `_bheapset`, `_bheapwalk`, `_bmalloc`, `_bmsize`, `_brealloc`
- `<alloc.h>`, no header: `brk`, `calloc`, `coreleft`, `farcalloc`, `farcoreleft`, `farfree`, `farheapcheck`, `farheapcheckfree`, `farheapchecknode`, `farheapfillfree`, `farheapwalk`, `farmalloc`, `farrealloc`, `free`, `heapcheck`, `heapcheckfree`, `heapchecknode`, `heapfillfree`, `heapwalk`, `malloc`, `realloc`, `sbrk`
- `<mem.h>`, no header: `memccpy`, `memchr`, `memcmp`, `memcpy`, `memicmp`, `memmove`, `memset`, `movedata`, `movmem`, `setmem`
- `<memory.h>`, not declared: `memicmp`, `movedata`

### String, number and math extensions (string.h, stdlib.h, float.h, math.h, time.h, search.h)

- `<string.h>`, not declared: `memicmp`, `movedata`, `strcmpi`, `stricmp`, `strnicmp`, `strnset`, `strrev`, `strset`
- `<stdlib.h>`, not declared: `ecvt`, `fcvt`, `gcvt`, `ltoa`, `ultoa`, `_fullpath`, `_makepath`, `_splitpath`, `_searchenv`, `_lrotl`, `_lrotr`, `_rotl`, `_rotr`, `swab`, `onexit`, `max`, `min`, `randomize`
- `<float.h>`, not declared: `_clear87`, `_control87`, `_fpreset`, `_status87`
- `<math.h>`, not declared: `cabs`, `matherr`
- `<time.h>`, not declared: `stime`
- `<search.h>`, not declared: `lfind`, `lsearch`

### Microsoft graphics (graph.h)

- `<graph.h>`, no header: `_arc`, `_clearscreen`, `_displaycursor`, `_ellipse`, `_floodfill`, `_getactivepage`, `_getarcinfo`, `_getbkcolor`, `_getcolor`, `_getcurrentposition`, `_getfillmask`, `_getfontinfo`, `_getgtextextent`, `_getimage`, `_getlinestyle`, `_getphyscoord`, `_getpixel`, `_gettextcolor`, `_gettextcursor`, `_gettextposition`, `_gettextwindow`, `_getvideoconfig`, `_getviewcoord`, `_getvisualpage`, `_getwindowcoord`, `_getwritemode`, `_grstatus`, `_imagesize`, `_lineto`, `_moveto`, `_outgtext`, `_outmem`, `_outtext`, `_pie`, `_polygon`, `_putimage`, `_rectangle`, `_registerfonts`, `_remapallpalette`, `_remappalette`, `_scrolltextwindow`, `_selectpalette`, `_setactivepage`, `_setbkcolor`, `_setcliprgn`, `_setcolor`, `_setfillmask`, `_setfont`, `_setgtextvector`, `_setlinestyle`, `_setpixel`, `_settextcolor`, `_settextcursor`, `_settextposition`, `_settextrows`, `_settextwindow`, `_setvideomode`, `_setvideomoderows`, `_setviewport`, `_setvieworg`, `_setvisualpage`, `_setwindow`, `_setwritemode`, `_unregisterfonts`, `_wrapon`

### Borland graphics (graphics.h)

- `<graphics.h>`, not declared: `_graphfreemem`, `_graphgetmem`
