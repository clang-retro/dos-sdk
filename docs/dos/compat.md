# Headers of the DOS compilers

The C library has these headers of Microsoft C and Turbo C, in addition
to the C and POSIX headers. Refer to [the console](../graphics-and-tui.md)
for `<conio.h>`, and to [near and far functions](library.md) for
`<malloc.h>`.

## process.h

The `spawn` functions run a program: `spawnl`, `spawnle`, `spawnlp`,
`spawnlpe`, `spawnv`, `spawnve`, `spawnvp` and `spawnvpe`.

- `P_WAIT` runs the program and gives its exit code. `P_OVERLAY` runs
  the program, and then the caller exits with the exit code of the
  program. `P_NOWAIT` needs the process kernel (`KERNEL.COM`, see
  `kernel.md`): it starts the program as a child process and gives its
  process ID. Without the kernel, DOS runs one program at a time, and
  `P_NOWAIT` gives -1 and sets `errno` to `EINVAL`.
- A name without an extension gets `.COM`, and then `.EXE`.
- The `p` functions look in the current directory, and then in the
  directories of `PATH`. A `;` separates the directories.
- The `e` functions give the environment that you supply. The other
  functions give `environ`.
- The arguments go to the program in the command tail. The command tail
  holds 126 bytes. When the arguments are longer, the function gives -1
  and sets `errno` to `E2BIG`. An argument with a space or a quote is in
  double quotes, and a quote in it is `\"`.
- Before the program runs, the caller gives the memory that its heap does
  not use back to DOS.

The `exec` functions (`execl`, `execv`, `execve` and the others) are the
`spawn` functions with `P_OVERLAY`. `system` runs the command processor
(`COMSPEC`, or `COMMAND.COM` from the `PATH`) with `/C`. It gives the
exit code times 256, as `waitpid` gives a status. `_cexit` does the work
of `exit` and then returns. `_c_exit` only returns.

On 16-bit Windows, the `spawn` and `exec` functions and `system` give -1
and set `errno` to `ENOSYS`.

```c
#include <process.h>
#include <stdio.h>

int main(void)
{
    int code = spawnlp(P_WAIT, "PKZIP", "PKZIP", "-a", "OUT.ZIP", "*.C", NULL);
    printf("PKZIP gave %d\n", code);
    return 0;
}
```

## direct.h and dir.h

- `_getdrive` and `getdisk` give the current drive: 1 is A: for
  `_getdrive`, and 0 is A: for `getdisk`. `_chdrive` and `setdisk` change
  it.
- `_getdcwd` and `getcurdir` give the current directory of a drive.
- `findfirst` and `findnext` find files that match a name with
  wildcards. The `struct ffblk` is the DOS disk transfer area while the
  function runs. After the function, the old disk transfer area is in
  use again.
- `fnsplit` splits a path into the drive, the directory, the name and
  the extension. `fnmerge` makes a path from these parts.
- `searchpath` finds a file in the current directory and the `PATH`.
- `mkdir` with one argument (the DOS form) is `_mkdir`. A call with two
  arguments (the POSIX form) goes to the `mkdir` of `<sys/stat.h>`.

## bios.h

The Microsoft C functions call the BIOS with `int86`: `_bios_disk` (INT
13h), `_bios_equiplist` (INT 11h), `_bios_keybrd` (INT 16h),
`_bios_memsize` (INT 12h), `_bios_printer` (INT 17h), `_bios_serialcom`
(INT 14h) and `_bios_timeofday` (INT 1Ah). The Turbo C names
(`biosdisk`, `bioscom`, `biosequip`, `bioskey`, `biosmemory`, `biosprint`
and `biostime`) call them.

## alloc.h and mem.h

- `farmalloc`, `farcalloc`, `farrealloc` and `farfree` use the far heap
  (`_fmalloc`). A block is at most 0xFFE0 bytes. For larger blocks, use
  `halloc`.
- `coreleft` gives the free bytes of the heap of `malloc`.
  `farcoreleft` gives the largest free DOS block, plus the memory that
  the program can give back to DOS.
- `brk` moves the end of the heap of `malloc`.
- `<mem.h>` has `memicmp`, `movedata`, `movmem` and `setmem`.

- The heap check functions of Turbo C examine the heap of `malloc`:
  `heapcheck`, `heapcheckfree`, `heapchecknode`, `heapfillfree` and
  `heapwalk`. The `farheap` functions examine the far heap. When the
  data pointers are far, the far heap is the heap of `malloc`.

## dos.h

`<dos.h>` has the DOS calls of Microsoft C and of Turbo C, in addition
to `int86`, `intdos` and the pointer macros.

- The `_dos_` functions of Microsoft C call INT 21h. They give 0, or
  the DOS error code: `_dos_open`, `_dos_creat`, `_dos_creatnew`,
  `_dos_read`, `_dos_write`, `_dos_close`, `_dos_findfirst`,
  `_dos_findnext`, `_dos_getfileattr`, `_dos_setfileattr`,
  `_dos_getftime`, `_dos_setftime`, `_dos_getdiskfree`, `_dos_getdrive`,
  `_dos_setdrive`, `_dos_getdate`, `_dos_setdate`, `_dos_gettime`,
  `_dos_settime`, `_dos_allocmem`, `_dos_setblock` and `_dos_freemem`.
- `_dos_creat` makes the file length 0 also when DOS does not do this.
- `_dos_allocmem` and `allocmem` first give unused memory of the program
  back to DOS. Thus a request can succeed when the program has all of
  the memory. A request for 0xFFFF paragraphs does not change the
  program. It gives the size of the largest free block.
- `_dosexterr` and `dosexterr` give the extended error (INT 21h
  function 59h). `struct DOSERROR` has the Microsoft names and the
  Borland names of the fields.
- `bdos` and `bdosptr` call a DOS function with a value in DX. `intr`
  calls an interrupt with a `struct REGPACK`. `geninterrupt` is a macro
  that does an INT instruction.
- `_harderr`, `_hardresume` and `_hardretn` (and the Turbo C names
  without the underscore) install a handler for INT 24h, the critical
  error interrupt. `_hardretn` makes the DOS call fail. `ctrlbrk`
  installs a handler for INT 23h (Ctrl-Break). When the handler gives
  0, the program stops.
- The Turbo C functions are `absread`, `abswrite`, `allocmem`,
  `freemem`, `setblock`, `country`, `dostounix`, `unixtodos`,
  `getdate`, `setdate`, `gettime`, `settime`, `getdfree`, `getdta`,
  `setdta`, `getfat`, `getfatd`, `getpsp`, `getcbrk`, `setcbrk`,
  `getverify`, `setverify`, `keep`, `parsfnm`, `randbrd`, `randbwr` and
  `sleep`.
- `absread` and `abswrite` use the packet form of INT 25h and INT 26h
  when the old form fails or when the sector number is more than 65535.
- POSIX also has a `getdate` function. When `_XOPEN_SOURCE` is 500 or
  more, `<dos.h>` does not declare the Turbo C `getdate`. The library
  name of the Turbo C function is `__dos_getdate`.
- In 16-bit Windows programs, the library does not have `keep`, the
  critical error handlers or `ctrlbrk`.

## io.h and share.h

- `filelength`, `chsize`, `eof` and `tell` operate on an open file.
  `chsize` writes zeros when it makes a file longer.
- `sopen` opens a file with a sharing mode of `<share.h>` (`SH_COMPAT`,
  `SH_DENYRW`, `SH_DENYWR`, `SH_DENYRD` and `SH_DENYNO`).
- `locking` (Microsoft C), `lock` and `unlock` (Turbo C) lock a part of
  a file. `LK_LOCK` tries 10 times, with 1 second between the tries.
- `_open`, `_creat`, `_read`, `_write` and `_close` call DOS directly.
  `_read` and `_write` do not change line ends. `creatnew` fails when the
  file exists. `creattemp` makes a file with a unique name in a
  directory.
- `_chmod` gives or sets the DOS attributes of a file. `getftime` and
  `setftime` use `struct ftime`. `ioctl` calls INT 21h function 44h.
- `umask` sets the permission bits that `open` and `creat` remove. A new
  file without write permission gets the read-only attribute.
- `ftime` of `<sys/timeb.h>` gives the time with milliseconds.

## malloc.h

`<malloc.h>` has the heap functions of Microsoft C:

- `_expand`, `_nexpand` and `_fexpand` change the size of a block, but
  do not move it.
- `_heapchk`, `_heapset`, `_heapwalk` and `_heapmin` examine, fill, walk
  and shrink the heap of `malloc`. The `_nheap` and `_fheap` functions
  do the same for the near heap and the far heap.
- `_freect`, `_memavl` and `_memmax` give the free memory of the near
  heap. `stackavail` gives the free bytes of the stack. `alloca` gets
  memory on the stack.
- The based heap functions (`_bheapseg`, `_bmalloc`, `_bfree` and the
  others) use a heap in one DOS segment. A `_segment` value identifies
  the heap. They are not in the library of 16-bit Windows programs.

## Other extensions

- `<string.h>`: `memicmp`, `movedata`, `stricmp`, `strcmpi`, `strnicmp`,
  `strnset`, `strrev` and `strset`.
- `<stdlib.h>`: `ecvt`, `fcvt`, `gcvt`, `ltoa`, `ultoa`, `_fullpath`,
  `_makepath`, `_splitpath`, `_searchenv`, `_lrotl`, `_lrotr`, `_rotl`,
  `_rotr`, `swab`, `onexit`, `randomize`, and the `max` and `min`
  macros. C++ does not get the `max` and `min` macros.
- `<float.h>`: `_control87`, `_clear87`, `_status87` and `_fpreset`
  operate on the x87 coprocessor. When there is no coprocessor, they
  operate on a copy of the control word in memory. The compiler does
  floating point in software. Thus these settings change only x87
  instructions in assembly code.
- `<math.h>`: `struct _complex` and the `cabs` macro. When the program
  includes `<complex.h>`, `cabs` is the C99 function.
- `<search.h>`: `lfind` and `lsearch`.
- `<time.h>`: `stime` sets the DOS date and time.
- `<stdio.h>`: `gets`.

`<math.h>` declares `matherr`, `_matherr` and `struct exception`
(`struct _exception` in C++). The library has a default `matherr` that
returns 0. The math functions of picolibc do not call `matherr`. They set
`errno` and the floating point status.
