# API completeness

This page gives the completeness of the DOS SDK. Completeness is the
percentage of a reference API that the `i8086-msdos` sysroot supplies.

**Completeness: 75%** (510 of 677 entries, small memory model, a
sysroot built from picolibc and dos-sdk of 2026-12-01).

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
| BIOS services (bios.h) | 14 | 14 | 100% |
| Console and I/O ports (conio.h) | 34 | 34 | 100% |
| Low-level file I/O (io.h, sys/stat.h, sys/timeb.h, sys/utime.h) | 15 | 40 | 37% |
| Directories and drives (direct.h, dir.h) | 20 | 20 | 100% |
| Processes (process.h) | 23 | 23 | 100% |
| Memory and heaps (malloc.h, alloc.h, mem.h, memory.h) | 44 | 88 | 50% |
| String, number and math extensions (string.h, stdlib.h, float.h, math.h, time.h, search.h) | 44 | 79 | 55% |
| Microsoft graphics (graph.h) | 65 | 65 | 100% |
| Borland graphics (graphics.h) | 81 | 81 | 100% |
| **All areas** | **510** | **677** | **75%** |

## Entries that are not present
### ISO C90 library

- `<stdio.h>`, not declared: `gets`

### DOS services (dos.h)

- `<dos.h>`, not declared: `_dos_allocmem`, `_dos_close`, `_dos_creat`, `_dos_creatnew`, `_dos_findfirst`, `_dos_findnext`, `_dos_freemem`, `_dos_getdate`, `_dos_getdiskfree`, `_dos_getdrive`, `_dos_getfileattr`, `_dos_getftime`, `_dos_gettime`, `_dos_open`, `_dos_read`, `_dos_setblock`, `_dos_setdate`, `_dos_setdrive`, `_dos_setfileattr`, `_dos_setftime`, `_dos_settime`, `_dos_write`, `_dosexterr`, `_harderr`, `_hardresume`, `_hardretn`, `bdos`, `absread`, `abswrite`, `allocmem`, `bdosptr`, `country`, `ctrlbrk`, `dosexterr`, `dostounix`, `freemem`, `geninterrupt`, `getcbrk`, `getdate`, `getdfree`, `getdta`, `getfat`, `getfatd`, `getpsp`, `gettime`, `getverify`, `harderr`, `hardresume`, `hardretn`, `intr`, `keep`, `parsfnm`, `randbrd`, `randbwr`, `setblock`, `setcbrk`, `setdate`, `setdta`, `settime`, `setverify`, `sleep`, `unixtodos`

### Low-level file I/O (io.h, sys/stat.h, sys/timeb.h, sys/utime.h)

- `<io.h>`, not declared: `chmod`, `chsize`, `eof`, `filelength`, `locking`, `mktemp`, `remove`, `rename`, `sopen`, `tell`, `umask`, `_chmod`, `_close`, `_creat`, `creatnew`, `creattemp`, `getftime`, `setftime`, `ioctl`, `lock`, `unlock`, `_open`, `_read`, `_write`
- `<sys/timeb.h>`, no definition: `ftime`

### Memory and heaps (malloc.h, alloc.h, mem.h, memory.h)

- `<malloc.h>`, not declared: `alloca`, `_expand`, `_fexpand`, `_fheapchk`, `_fheapmin`, `_fheapset`, `_fheapwalk`, `_freect`, `_heapchk`, `_heapmin`, `_heapset`, `_heapwalk`, `_memavl`, `_memmax`, `_nexpand`, `_nheapchk`, `_nheapmin`, `_nheapset`, `_nheapwalk`, `stackavail`, `_bcalloc`, `_bexpand`, `_bfree`, `_bfreeseg`, `_bheapchk`, `_bheapmin`, `_bheapseg`, `_bheapset`, `_bheapwalk`, `_bmalloc`, `_bmsize`, `_brealloc`
- `<alloc.h>`, not declared: `farheapcheck`, `farheapcheckfree`, `farheapchecknode`, `farheapfillfree`, `farheapwalk`, `heapcheck`, `heapcheckfree`, `heapchecknode`, `heapfillfree`, `heapwalk`
- `<memory.h>`, not declared: `memicmp`, `movedata`

### String, number and math extensions (string.h, stdlib.h, float.h, math.h, time.h, search.h)

- `<string.h>`, not declared: `memicmp`, `movedata`, `strcmpi`, `stricmp`, `strnicmp`, `strnset`, `strrev`, `strset`
- `<stdlib.h>`, not declared: `ecvt`, `fcvt`, `gcvt`, `ltoa`, `ultoa`, `_fullpath`, `_makepath`, `_splitpath`, `_searchenv`, `_lrotl`, `_lrotr`, `_rotl`, `_rotr`, `swab`, `onexit`, `max`, `min`, `randomize`
- `<float.h>`, not declared: `_clear87`, `_control87`, `_fpreset`, `_status87`
- `<math.h>`, not declared: `cabs`, `matherr`
- `<time.h>`, not declared: `stime`
- `<search.h>`, not declared: `lfind`, `lsearch`
