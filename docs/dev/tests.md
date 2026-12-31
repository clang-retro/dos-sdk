# Tests

```sh
BIN=~/llvm-build/bin SYSROOT=$PWD/sysroot \
EMU2=/path/to/emu2 sh tests/run-tests.sh
```

This builds each test for each model at `-O0`, `-Os` and `-O2` and runs
it in emu2:

- `tests/libc/libc.c`: malloc, printf and strtod, qsort, setjmp, files,
  directories, constructors, destructors and `atexit`, environment, time.
- `tests/libc/hello.c`: command-line arguments.
- `tests/libc/stdin.c`: reading lines from standard input.
- `tests/libc/textmode.c`: text and binary files, `O_TEXT`, `O_BINARY`,
  `_fmode`, `setmode`, and `ftell`/`fseek` in text files.
- `tests/libc/random.c`: `getentropy`, `arc4random`, `arc4random_uniform`
  and `arc4random_buf`. It runs twice, and the two runs must print
  different first values.
- `tests/libc/halloc.c`: `halloc` and `hfree` blocks over 64 KiB next to
  `malloc` (not built for tiny).
- `tests/libc/nearfar.c`: the far string functions, the near and far
  heaps, and the standard names with near and far pointers, as C and as
  C++ (also on Windows).
- `tests/libc/bigstack.c`: a 16 KiB stack from `option stack`, with heap
  blocks next to it (not built for tiny).
- `tests/libc/fsys.c`: `opendir` and `readdir`, `stat` on directories,
  `realpath`, `chmod`, `truncate`, `utime` and `statvfs` (built with
  `-DEMU2`, which skips the checks that emu2 does not support: it does
  not set file attributes or times).
- `tests/cxx/cxx.cpp`: virtual functions, `vector`, `unique_ptr`,
  `shared_ptr`, `std::function`, `string`, `map`, `sort`, function-local
  statics and global constructors and destructors.
- `tests/cxx/oop.cpp`: inheritance, `dynamic_cast` and `typeid` with
  `-frtti`.
- `tests/cxx/iohello.cpp`: `std::cout` and `std::cerr` with strings and
  integers (tiny, small and compact).
- `tests/cxx/iobasic.cpp`: `std::cout`, `std::cin` and `std::cerr`,
  string streams, integers and strings (small, at `-Os` and `-O2`).
- `tests/cxx/iostream.cpp`, `tests/cxx/wchar.cpp`, `tests/cxx/fs.cpp`:
  all of iostreams with file streams, manipulators and floating point;
  wide strings and streams, `<cwchar>` and the locale's facets;
  `<filesystem>` (medium, large, huge and huge16; `fs.cpp` is built with
  `-DEMU2`, which skips file times and permissions).
- `tests/cxx/syncio.cpp`: `sync_with_stdio(false)` and back keeps what
  `cout` and `cin` buffered, with `wcout` too in the models with far code
  (small at `-Os` and `-O2`; medium, large, huge and huge16). Its input
  is a DOS text file with CR LF line ends. A stream gives back the
  characters that it read ahead, and counts a CR for each LF, as stdio
  does. A text file with LF line ends only gives back too many bytes:
  open such a file in binary mode.
- `tests/cxx/demangle.cpp`: `abi::__cxa_demangle` (medium, large, huge
  and huge16).
- `tests/cxx/except.cpp`: exceptions with `-fexceptions`: throwing and
  catching by type and base class, destructors during unwinding,
  rethrow, `catch (...)`, constructors that throw, `std::out_of_range`,
  `std::bad_alloc`, `std::exception_ptr` and `std::uncaught_exceptions`.
  `NO_CXX=1` skips it.
- `tests/libc/intr.c`: `__interrupt` handlers with `union INTPACK` and
  with Microsoft C parameters, called with INT (also with another `DS`),
  through a pointer and with `_chain_intr`, and a timer interrupt handler
  that interrupts the program while it computes.
- `tests/dos/conio.c`: `<conio.h>` text windows, colors and screen
  copies, `int86` and `intdos`, and `delay`.
- `tests/libc/dosapi.c`: the headers of the DOS compilers. It does the
  BIOS calls of `<bios.h>`, the drive and directory functions of
  `<direct.h>` and `<dir.h>` (`findfirst`, `fnsplit`, `mkdir` with one
  and with two arguments), the far heap of `<alloc.h>` and the functions
  of `<mem.h>`. Then it runs itself with `spawnl` and `spawnve` and
  checks the exit codes, the arguments and the environment. It runs
  under script(1), as the conio test does.
- `tests/libc/dosext.c`: the DOS calls of `<dos.h>` (the `_dos_`
  functions and the Turbo C functions: date, time, drives, DOS memory,
  `bdos`, `intr`, the DTA, the extended error and `parsfnm`), and the
  functions of `<io.h>`. emu2 and DOSBox do not have all of the DOS
  calls. Thus some checks also accept the error of a missing call.
- `tests/libc/libext.c`: the heap functions of `<malloc.h>` and
  `<alloc.h>` (check, fill, walk, shrink, `_expand` and the based
  heap), the extensions of `<string.h>` and `<stdlib.h>`, `<float.h>`,
  `cabs`, `lfind`, `lsearch` and `onexit`.
- `tests/builtins/rtt.c`: 32 and 64-bit integer and soft float builtins
  against results computed on the host by `tests/builtins/gen.py`.

The tests of the graphics and text-mode libraries (`<graph.h>`, curses,
cwin, CXL, tui and Turbo Vision) are in
[clang-retro/consoleui](https://github.com/clang-retro/consoleui).

The resident program test runs in DOSBox, which keeps programs resident
as DOS does (emu2 does not):

```sh
BIN=~/llvm-build/bin SYSROOT=$PWD/sysroot \
sh tests/run-tsr-tests.sh
```

`tests/tsr/tsr.c` hooks INT 60h and the clock (INT 1Ch, chained) and stays
resident with `_dos_keep(0, 0)`, in each model at `-O0` and `-Os`; then
`tests/tsr/check.c` fills all the free DOS memory, which would overwrite
the resident program if it kept too little, and calls INT 60h twice.

The process kernel test also runs in DOSBox:

```sh
BIN=~/llvm-build/bin SYSROOT=$PWD/sysroot \
sh tests/run-kernel-tests.sh
```

It builds `KERNEL.COM` and the kernel images (`kernel/build.sh`), loads
the kernel twice, and runs `tests/kernel/check.c`. That program fills all
the free DOS memory, then reads the timer ticks of the kernel 3 BIOS
clock ticks apart. Then it runs `tests/kernel/fork.c` in each memory
model. That program tests `fork`, `waitpid` with and without `WNOHANG`,
the exit status, separate data in parent and child, `getpid`, file
handles that parent and child share, and `sched_yield`. It also runs
`tests/kernel/preempt.c` in each model: two processes in busy loops that
do not call DOS, which take turns only when the timer switches them. And
it runs `tests/kernel/pipe.c` in each model: 64 KiB through a pipe, the
end of the data, a broken pipe, `dup2` of a pipe to standard output,
`kill` of a child in a busy loop, a signal handler in a child, `SIGTERM`
to a child that waits for a pipe, `SIGCHLD`, and process groups. And it
runs `tests/kernel/exec.c` in each model. A child runs the plain DOS
program `tests/kernel/exechild.c` (`EXECHILD.EXE`) in place of itself.
The test checks the exit code, that the parent continues while the
program runs, a program that reads a pipe, `posix_spawn` with file
actions, `spawn` with `P_NOWAIT`, `SIGTERM` to a child that runs a
program, and a program that is not there. And it runs
`tests/kernel/fpu.c` in each model: two processes in long x87 loops,
each with its own numbers and control word, and a control word that
must stay the same over `waitpid`. And it runs `tests/kernel/idle.c` in
each model: the parent turns the interrupts off and calls INT 28h until
the child puts a key in the BIOS keyboard buffer. The process tests also
run as 32-bit programs (DOS/32A), where the C library has the kernel,
when the i386-msdos sysroot is there (`SYSROOT32`). Then the test
unloads the kernel and checks that it is gone. Set `MODELS` to test fewer
memory models. Refer to [the process kernel](../dos/kernel.md).

The mouse driver has host tests and QEMU tests:

```sh
sh tests/mouse/run-host-tests.sh
BIN=~/llvm-build/bin SYSROOT=$PWD/sysroot OUT=$PWD/mouse-bin MTEST=1 \
  sh mouse/build.sh
sh tests/mouse/qemu-mouse.sh FD13LITE.img mouse-bin
```

The host tests compile the decoders, the touchpad gestures and the
pointer state with the host C compiler. The QEMU tests start FreeDOS 1.3
with a PS/2 mouse and a serial mouse, and send motion, buttons and the
wheel through the QEMU monitor. Refer to
[Mouse driver details](../mouse/details.md#tests).

The 16-bit Windows tests, which run in Wine, are in clang-retro/win16-sdk
(`tests/run-tests.sh`), and the 32-bit Windows ones in clang-retro/win32-sdk.

