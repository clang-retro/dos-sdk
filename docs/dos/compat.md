# Headers of the DOS compilers

The C library has these headers of Microsoft C and Turbo C, in addition
to the C and POSIX headers. Refer to [the console](../graphics-and-tui.md)
for `<conio.h>`, and to [near and far functions](library.md) for
`<malloc.h>`.

## process.h

The `spawn` functions run a program: `spawnl`, `spawnle`, `spawnlp`,
`spawnlpe`, `spawnv`, `spawnve`, `spawnvp` and `spawnvpe`.

- DOS runs one program at a time. Thus `P_WAIT` runs the program and
  gives its exit code. `P_OVERLAY` runs the program, and then the caller
  exits with the exit code of the program. `P_NOWAIT` gives -1 and sets
  `errno` to `EINVAL`.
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

The heap check functions of Turbo C (`heapcheck`, `heapwalk` and the
others) are not in the library.
