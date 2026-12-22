# Mac OS X on PowerPC: tests in QEMU

`tests/run-macosx-tests.sh` builds tests with clang for
`powerpc-apple-macosx10.4`, links them with Apple's ld64 against a 10.4
SDK, and runs them on Mac OS X 10.4 (Tiger) in QEMU. With
`OSX_VERSION=10.0` it does the same for Mac OS X 10.0, and with
`OSX_VERSION=10.5` it runs the 10.4 builds on Mac OS X 10.5 (see the end
of this file).

## What you need

- clang from clang-retro/llvm with PowerPC Darwin support.
- Apple's assembler and linker for PowerPC: `scripts/build-cctools-ppc.sh`.
- A Mac OS X SDK. Use the sysroots of
  [clang-retro/macosx-sdk](https://github.com/clang-retro/macosx-sdk)
  (`./build-sysroot.sh` there makes `sysroots/macosx10.0` to
  `sysroots/macosx10.5`). Every file in them can be passed on. The
  `macosx10.4` sysroot of the toolchain packages has the 10.4 one as
  `MacOSX10.4.sdk`, and the `macosx10.0` sysroot has the 10.0 one as
  `MacOSX10.0.sdk`. Apple's `MacOSX10.4.0.sdk` (Xcode 2.0) and
  `MacOSX10.4u.sdk` (Xcode 2.5 or 3.1) also work, but Apple's license
  does not allow us to ship them.
- `qemu-system-ppc`, `dosfstools` and `mtools`
  (`apt install qemu-system-ppc dosfstools mtools`).
- A disk image with Mac OS X 10.4 for PowerPC installed and the test
  runner from `macosx/guest` set up in it (below).

## Making the guest image

1. If the DVD image is a bare HFS+ volume (`file` says "Apple HFS Plus"
   rather than showing a partition map), OpenBIOS can't boot it. Wrap it
   first: `python3 macosx/apm-wrap.py tiger.iso dvd.img`.

2. Boot the installer:

       qemu-img create -f qcow2 tiger.qcow2 20G
       qemu-system-ppc -M mac99,via=pmu -cpu G4 -m 1024 \
         -drive file=tiger.qcow2,format=qcow2,media=disk \
         -drive file=dvd.img,format=raw,media=cdrom -boot d

   Use Utilities > Disk Utility to erase the 20 GB disk (Mac OS Extended),
   then install. The install takes about 30 minutes without KVM.

3. When the installer has finished (it restarts into the DVD again),
   open Utilities > Terminal, which runs as root, and add the runner to
   the installed volume (`/Volumes/Untitled` unless you renamed it):

       T=/Volumes/Untitled
       mkdir -p $T/usr/local/bin
       # put macosx/guest/clangretro-testrunner in $T/usr/local/bin and
       # org.clang-retro.testrunner.plist in $T/Library/LaunchDaemons,
       # for example by pasting them into  cat > FILE <<'EOF'
       chmod 755 $T/usr/local/bin/clangretro-testrunner
       chmod 644 $T/Library/LaunchDaemons/org.clang-retro.testrunner.plist
       $T/usr/sbin/chown root:wheel $T/Library/LaunchDaemons/org.clang-retro.testrunner.plist
       touch $T/var/db/.AppleSetupDone

   The last line skips the Setup Assistant: the tests need no user
   account, since the runner starts from launchd before anyone logs in.
   The installer can't mount FAT disks, so the files can't come from one
   here. On the installed system, `macosx/guest/install.sh` does the same
   from a FAT disk.

4. Quit QEMU. The disk image is now the test image.

Driving the installer headless: QEMU's monitor `screendump` gives
screenshots and `sendkey` types. 10.4 does not follow `usb-tablet`
absolute positions, so move the USB mouse (`mouse_set` to it) in small
relative steps and check where the pointer landed.

The runner (`/usr/local/bin/clangretro-testrunner`, started by
`/Library/LaunchDaemons/org.clang-retro.testrunner.plist`) waits up to three
minutes after boot for a disk named `CDTEST` with a `run.sh` on it. If one
appears, it runs the script in `/tmp/cdtest`, writes the output to
`OUT.TXT` and `DONE.TXT` on that disk, and shuts the machine down. With no
such disk it does nothing.

## Running the tests

    PATH=/path/to/cctools-ppc/bin:$PATH \
    BIN=/path/to/llvm/build/bin SDK=/path/to/macosx-sdk/sysroots/macosx10.4 \
    OSX_IMAGE=tiger.qcow2 tests/run-macosx-tests.sh

QEMU runs the image with `snapshot=on`, so the image is not changed. Each
test is built for PIC and `-mdynamic-no-pic`, at `-O0`, `-Os` and `-O2`,
for G3 and G4. QEMU without KVM is slow: allow a few minutes for boot.

The tests:

- `tests/macosx/abi.c` calls into libSystem, which Apple built with gcc:
  varargs with doubles and long longs, struct returns, callbacks from
  `qsort` and `bsearch`, `setjmp`, `errno`, stdio, constructors and
  `atexit`. It also checks struct layout and `bool` size against gcc's.
- `tests/macosx/builtins.c` uses the compiler's helper functions: 64-bit
  division and shifts, conversions between floating point and 64-bit
  integers, and on 10.4 the 128-bit long double arithmetic. It also calls
  `assert()`, which on 10.0 to 10.3 needs `__eprintf` from the helpers.
- `tests/macosx/objc.m` is Objective-C with Foundation: classes, instance
  variables, categories, protocols, `super`, struct and float returns,
  string literals, collections and `NS_DURING` exceptions, plus `@try`
  from 10.3. It links with `-framework Foundation -lobjc`.
- `tests/macosx/cxx.cpp` is C++17 with libc++: virtual calls,
  `dynamic_cast`, exceptions thrown through frames with destructors, and
  containers. It runs only when `LIBCXX` is set (see below).
- `tests/macosx/c99.c` uses the C99 library: float and long double math,
  the classification macros, `<fenv.h>` rounding modes, and the `long long`
  and `intmax_t` functions. On 10.0 it links with `-lc99` (see below).
- `tests/libc/hello.c` and `tests/libc/stdin.c`, shared with the DOS tests.

## Compiler helpers and the linker

clang calls helper functions for things PowerPC has no instruction for,
such as 64-bit division. `scripts/build-builtins-macosx.sh` builds them
from compiler-rt into `libclang_rt.ppc_osx.a` in clang's resource
directory:

    PATH=/path/to/cctools-ppc/bin:$PATH \
    LLVM_SRC=/path/to/llvm BIN=/path/to/llvm/build/bin \
    scripts/build-builtins-macosx.sh

With it installed, programs for 10.0 to 10.3 take the helpers from it and
need only libSystem; this is what makes the 10.2.8 SDK usable, since it
has no helper library of its own. Programs for 10.4 and 10.5 still use
`libgcc_s.1.dylib` first, like Apple's GCC 4, and this library after it.
Without it, 10.0 to 10.3 fall back to the 10.0 Developer Tools'
`libcc_dynamic.a`.

Set `SDK` to the 10.4 SDK as well, and the library also gets emulated
thread-local storage (`emutls.c`) and the atomic library functions
(`atomic.c`). C++ `thread_local` and `std::atomic` of large types need
them on 10.4 and 10.5, and libc++ with threads needs them too.

clang uses `powerpc-apple-darwin8-ld` as the linker when it finds it next
to itself, in a `-B` directory or on `PATH`, so `LD` and `--ld-path` are
only needed for another linker.

## Objective-C

clang uses Apple's fragile (Objective-C 1) runtime on PowerPC, the only one
Apple shipped there, so nothing beyond `-framework Foundation` is needed.
For 10.0 and 10.1, which have no `__CFConstantStringClassReference`, `@"..."`
literals become NSConstantString objects from Foundation instead of
CFStrings. 10.0's libraries use a flat namespace, so name `-lobjc` as well
when linking for it. `@try` needs `objc_exception_try_enter`, which libobjc
has from 10.3; `NS_DURING` works everywhere.

## C++

`scripts/build-libcxx-macosx.sh` builds static libc++, libc++abi and
libunwind. For 10.4 and later, they have threads, locales, wide
characters and `<filesystem>`. This needs clang-retro's llvm-project and
the builtins built with `SDK` set (see above). For 10.0 to 10.3, they
have threads, wide characters and the monotonic clock (on `libc99.a`, see
below), but no locales, streams or `<filesystem>`. With `MINIMAL=1`, they
have none of these parts. For 10.4 and 10.5:

    PATH=/path/to/cctools-ppc/bin:$PATH \
    LLVM_SRC=/path/to/llvm BIN=/path/to/llvm/build/bin \
    SDK=/path/to/macosx-sdk/sysroots/macosx10.4 PREFIX=$PWD/libcxx-macosx \
    scripts/build-libcxx-macosx.sh

Build programs with `-nostdinc++ -isystem $PREFIX/include/c++/v1` and link
with `-nostdlib++ -L$PREFIX/lib -lc++ -lc++abi -lunwind`. Set
`LIBCXX=$PREFIX` for the test runner to add the C++ test.

For 10.0, prepare the sysroot as below, then run the script with
`OSX_VERSION=10.0` and `SDK` set to the sysroot, and link programs with
`-lc99` as well.

## Intel and fat programs

`ARCH=i386` builds the scripts' libraries for Intel Mac OS X 10.4 and
later. Use the `macosx10.4` sysroot of macosx-sdk (or `MacOSX10.4u.sdk`):
it has the libraries of both processors.
clang uses emulated thread-local variables for 32-bit Mac OS X before
10.7 on PowerPC and on Intel.

`scripts/build-runtime-macosx.sh` builds libc++ and the builtins for both
processors and joins the libraries with `lipo` into fat libraries. CI
builds the result as the `macosx10.4` sysroot, with the 10.4 SDK of
macosx-sdk in `MacOSX10.4.sdk`. That sysroot has no closed-source files
from Apple. `packaging/get-toolchain.sh -s macosx10.4 DIR` downloads it
into `DIR/macosx10.4`. Compile with
`-isysroot DIR/macosx10.4/MacOSX10.4.sdk`.

To make a fat program, link it once for each processor and join the two
programs with `powerpc-apple-darwin8-lipo -create`.

## The macos11 sysroot

The `macos11` sysroot is for 64-bit macOS 11 and later, on x86_64 and
arm64. It has one folder, `MacOSX.sdk`: the SDK of the newest macOS
release. The `tools/make-macos11.py` script of
[clang-retro/macosx-sdk](https://github.com/clang-retro/macosx-sdk)
makes it from the 10.5 sysroot. It has headers, the libc++ headers and
text stub libraries (`.tbd`). No file in it comes from Apple's SDKs.

Use it with clang 18 or later and ld64.lld. For example, on Ubuntu:

    packaging/get-toolchain.sh -s macos11 ~/retro
    clang++-18 --target=arm64-apple-macos11 -isysroot ~/retro/macos11/MacOSX.sdk \
      -fuse-ld=lld -std=c++17 hello.cpp -o hello-arm64

The CI of other repositories uses this sysroot to compile and link for
macOS on Linux runners. Linux cannot run the programs.

## The macosx10.0 sysroot

A program built for 10.0 runs on Mac OS X 10.0 to 10.5 on PowerPC. CI
builds the `macosx10.0` sysroot for these programs. It has:

- `MacOSX10.0.sdk`: the 10.0 SDK of macosx-sdk, with `libc99.a` and its
  headers in `usr/local` (see "The C99 library for 10.0"),
- `include/c++/v1` and `lib`: libc++, libc++abi and libunwind for 10.0
  on PowerPC (with threads and wide characters, but no locales, streams or
  `<filesystem>`),
- `lib/darwin/libclang_rt.ppc_osx.a`: the builtins, with emulated TLS.

The sysroot has no closed-source files from Apple.
`packaging/get-toolchain.sh -s macosx10.0 DIR` downloads it into
`DIR/macosx10.0`. Copy `DIR/macosx10.0/lib/darwin/*` into
`<clang resource dir>/lib/darwin`: without the builtins there, clang
links `libcc_dynamic.a`, which the sysroot does not have. Build a
program with:

    S=DIR/macosx10.0
    clang++ --target=powerpc-apple-macosx10.0 -isysroot $S/MacOSX10.0.sdk \
      -nostdinc++ -isystem $S/include/c++/v1 x.cpp -nostdlib++ -L$S/lib \
      -lc++ -lc++abi -lunwind -lc99 \
      -fuse-ld=$(command -v powerpc-apple-darwin8-ld) -o x

`OSX_VERSION=10.0 scripts/build-runtime-macosx.sh` builds the libraries.
It also runs the link checks of `tests/macosx-link/check.sh` for 10.0.

## The C99 library for 10.0

Mac OS X 10.0 to 10.2 have little of C99's library: no float or long double
math (`sinf`, `roundl`), no `round`, `trunc` or `fma`, no `<fenv.h>`,
`<wchar.h>`, `llabs` or `strtoll`. 10.3 has nearly all of it. For C++, and
for C programs that want them, add them to a 10.0 sysroot:

    PATH=/path/to/cctools-ppc/bin:$PATH \
    PICOLIBC_SRC=/path/to/picolibc BIN=/path/to/llvm/build/bin \
    SYSROOT=/path/to/sysroot scripts/build-c99-macosx.sh

For a sysroot made from Apple's 10.0 files (see "A sysroot from
Apple's files" below), first run
`scripts/fix-macosx-10.0-headers.sh /path/to/sysroot`: 10.0 declares
`intptr_t` and `uintptr_t` as pointers, and the script makes them
integers. The sysroots of macosx-sdk have the 10.4 headers, which
need no fix. The library script builds `libc99.a`:

- the float functions, the double ones 10.0 lacks and `<fenv.h>` from
  picolibc's libm. It takes nothing that libSystem already has, so
  programs keep Apple's `sin` and `printf`;
- the long double functions, which call the double ones (long double is
  double before 10.4);
- `llabs`, `lldiv`, `strtoll` and the like, on the BSD `strtoq`;
- the `<wchar.h>` and `<wctype.h>` functions (UTF-8, and the character
  classes of ASCII and Latin-1);
- `dlopen` and the other `<dlfcn.h>` functions, over dyld's `NS...`
  functions;
- recursive mutexes for 10.0 and 10.1;
- `localtime_r`, `gmtime_r`, `strerror_r`, the `getpw`/`getgr` `_r`
  functions, `pread`, `pwrite`, `poll`, `inet_pton`, `inet_ntop`,
  `__cxa_atexit`, `_NSGetExecutablePath` and the `OSSpinLock` functions.

A function goes into the library only when the sysroot's libSystem does
not have it.

It installs the library in `usr/local/lib` of the sysroot and headers in
`usr/local/include`: additions to `<math.h>`, `<stdlib.h>`, `<inttypes.h>`
and `<ctype.h>` (whose functions 10.0 has only as macros), and a `<fenv.h>`
and `<wchar.h>` with the types. Other headers declare what libSystem
has but the 10.0 headers do not (`nanosleep`, `tzname`, `malloc_size`),
give the types they lack (`socklen_t`, `useconds_t`), give C linkage to
`<mach-o/dyld.h>`, `<mach/mach_time.h>`, `<sched.h>` and
`<crt_externs.h>`, and add an `<AvailabilityMacros.h>` and an
`<alloca.h>`. clang searches `usr/local/include` first, and each header
includes the system's. Link with `-lc99`.

The sysroots of macosx-sdk have the 10.4 headers, which already declare
these functions; the headers of libc99 then only add what the 10.4
headers do not have for 10.0 (such as the recursive mutexes and the
classification macros).

`fix-macosx-10.0-headers.sh` also fixes the `extern "Objective-C"` block
of `<NSJavaSetup.h>` and gives C linkage to `FOUNDATION_EXPORT` and
`APPKIT_EXTERN`, so that Objective-C++ code links to Foundation and
AppKit.

clang itself accepts 10.0's `typedef int wchar_t` in `<stdlib.h>`, which
C++ would reject, in system headers.

## Mac OS X 10.0

Set `OSX_VERSION=10.0`, point `SDK` at a 10.0 sysroot and `OSX_IMAGE` at a
10.0 image. All 84 tests pass, with `LIBCXX` set and the sysroot prepared as
in "The C99 library for 10.0". This is so with the `macosx10.0` sysroot of
macosx-sdk and with a sysroot made from Apple's files as below.

### A sysroot from Apple's files

There was no SDK for 10.0. The `macosx10.0` sysroot of macosx-sdk is
the easy way. To make one from Apple's files instead, take them from
three places:

- headers and `usr/lib/libcc_dynamic.a` from the Developer Tools CD
  (`Developer.pax.gz` in its `Developer.pkg`),
- `usr/lib/crt1.o`, `dylib1.o`, `bundle1.o`, `gcrt1.o` and
  `System/Library/Frameworks` from `Essentials.pax.gz` on the install CD,
- the framework binaries and their `Versions/Current` links,
  `System/Library/PrivateFrameworks` and the dylibs of `usr/lib`
  (`libobjc.A.dylib` and the others), from an installed 10.0 system (the
  guest image's HFS+ partition, read with `7z x`). Essentials.pax.gz has
  only the framework headers, so without them Objective-C programs don't
  link. 7z writes symbolic links as small files that hold the target;
  make them links again. ld64 reads the libraries that each framework
  uses, so they must all be there.
- `usr/lib/libSystem.B.dylib` and `libSystem.dylib` from the root of the
  install CD.

The 10.0 libSystem has no `strtoll` or `gmtime_r`, and its `scanf` reads
`%lld` as a 32-bit long, so `tests/macosx/abi.c` uses `strtoq`, `gmtime`
and `%ld` there.

For 10.0 the clang driver passes ld64 `-commons use_dylibs`, because
10.0's `crt1.o` has common symbols, such as `__cthread_init_routine`, that
libSystem defines too, and 10.0's dyld will not run a program that defines
them twice. It links our builtins (or `libcc_dynamic.a`) in place of
`libgcc_s.1.dylib`, which 10.0 does not have. Other ld64 output (two-level namespace,
`LC_UUID`, `LC_VERSION_MIN_MACOSX` and so on) runs on 10.0 as it is.

### The guest image

The 10.0 installer hangs in QEMU before its window appears, so install by
hand from single-user mode:

1. Make a 4 GB disk with an HFS+ volume behind a partition map:

       truncate -s 4G vol.img && mkfs.hfsplus -v MacOSX vol.img
       python3 macosx/apm-wrap.py vol.img disk.raw
       qemu-img convert -O qcow2 disk.raw osx100.qcow2

   The installer has no gzip, so unpack the packages for it, each onto a
   raw disk of its own:

       zcat Essentials.pax.gz >ess.raw; zcat BSD.pax.gz >bsd.raw

2. Boot the CD in single-user mode on the cuda machine, which has an ADB
   keyboard (the keyboard did not work with `via=pmu`):

       qemu-system-ppc -M mac99 -cpu G4 -m 512 \
         -drive file=osx100.qcow2,format=qcow2,media=disk \
         -drive file=install.iso,format=raw,media=cdrom \
         -drive file=ess.raw,format=raw,media=disk,snapshot=on \
         -boot d -prom-env 'boot-args=-v -s'

3. At the `localhost#` prompt (the hard disk is `disk0`, the raw package
   disk `disk1`):

       /sbin/fsck_hfs -y /dev/rdisk0s2
       /sbin/mount_hfs /dev/disk0s2 /tmp
       cd /tmp && pax -r -pe -f /dev/rdisk1

   `pax` may stop at the end of the disk instead of returning; once the
   disk is quiet, Control-C is fine. Reboot with `bsd.raw` in place of
   `ess.raw` and unpack that the same way. Then copy the base system,
   which the installer takes from the CD itself, and add BootX:

       /tmp/usr/bin/ditto -bom /System/Library/CoreServices/BaseSystem.bom / /tmp
       cp /usr/standalone/ppc/bootx.bootinfo /tmp/System/Library/CoreServices/BootX
       echo LANGUAGE=English >/tmp/var/log/CDIS.custom
       mkdir -p /tmp/Library/StartupItems/ClangRetroTest

   10.0's `/etc/rc` reads `/var/log/CDIS.custom` and stops if it is
   missing. Put the two files from `macosx/guest-10.0/ClangRetroTest` in
   that folder (type them in with `cat > FILE <<'EOF'`),
   `chmod 755` the script, and `umount /dev/disk0s2`.

4. The volume is not blessed, so boot it by naming BootX:

       qemu-system-ppc -M mac99 -cpu G4 -m 512 \
         -drive file=osx100.qcow2,format=qcow2,media=disk -boot c \
         -prom-env 'boot-device=hd:,\System\Library\CoreServices\BootX'

10.0 has no launchd, so the runner is a StartupItem that SystemStarter
runs after the Disks item has mounted the `CDTEST` disk. It waits 30
seconds for it, then does the same as the 10.4 runner.

## Mac OS X 10.5

`OSX_VERSION=10.5` builds the tests for 10.4 against the 10.4 SDK, as
usual, and runs them on a 10.5 image. They pass, 84 of 84 with `LIBCXX`
set, on 10.5.4
(9E25). Building against the 10.5 SDK is a later step.

To make the image, install from the 10.5 DVD on `-M mac99,via=pmu -cpu G4
-m 1024` as for 10.4:

- Partition from Utilities > Terminal, since the installer has no
  `installer` command:
  `diskutil partitionDisk disk0 1 APMFormat JHFS+ Mac 100%`.
- In the installer, Customize and leave out printer drivers, languages and
  X11. The base system needs 6 GB.
- The install ends with "Install Failed: could not make the computer start
  up from the volume". Only the bless step failed; the files are all
  there.
- Before quitting QEMU, add the 10.4 runner from `macosx/guest` to
  `/Volumes/Mac` from Terminal, as in step 3 for 10.4.
- Boot it with
  `-prom-env 'boot-device=hd:,\System\Library\CoreServices\BootX'`.
  The script passes this for 10.5.
