# macOS 11 and later (Apple silicon and Intel)

The toolchain makes programs for macOS 11 and later on Apple silicon
(arm64) and on 64-bit Intel (x86_64). It can also make universal
programs that have the two parts. The sysroot is `sysroots/macos11`: the
clean-room SDK of the newest macOS release (`MacOSX.sdk`) from
[clang-retro/macosx-sdk](https://github.com/clang-retro/macosx-sdk), and
the builtins of compiler-rt (`lib/darwin`). No file in it comes from
Apple.

## Install

Install the toolchain and the Mac sysroots:

    curl -fsSL https://clang-retro.github.io/install.sh | sh -s -- macosx

## Configuration files

| File | Output |
| --- | --- |
| `macos11-arm64.cfg` | Programs for Apple silicon (arm64) |
| `macos11-x86_64.cfg` | Programs for 64-bit Intel (x86_64) |
| `macos11.cfg` | Universal programs (arm64 and x86_64) |

Each file sets the target, the sysroot, the linker (`ld64.lld`) and the
builtins.

    clang --config=macos11.cfg -O2 hello.c -o hello
    clang++ --config=macos11-arm64.cfg -std=c++17 -O2 app.cpp -o app
    clang --config=macos11.cfg -fobjc-arc -framework Foundation app.m -o app

`ld64.lld` signs arm64 programs ad hoc, as macOS requires. For a
universal program, clang compiles each file two times and `llvm-lipo`
joins the two parts.

## Select the oldest macOS release

As in Xcode, the SDK is that of the newest macOS release. One setting
gives the oldest release that your program supports:
`-mmacos-version-min=VERSION` (default 11.0), or
`CMAKE_OSX_DEPLOYMENT_TARGET` with CMake. The program then starts on
that release and later. clang warns about each call to a function that
is newer than VERSION, if the call is not in an `@available` check. Add
`-Werror=unguarded-availability-new` to make these warnings errors.

    clang --config=macos11-arm64.cfg -mmacos-version-min=13.0 hello.c -o hello
    cmake -B build -DCLANG_RETRO_TARGET=macos11 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0

## Tools

The toolchain has these tools for Mach-O files:

| Tool | Function |
| --- | --- |
| `ld64.lld` | Links Mach-O programs and libraries |
| `llvm-lipo` | Makes, examines and divides universal files |
| `llvm-install-name-tool` | Changes the install names and run paths of libraries |
| `llvm-otool` | Shows the contents of Mach-O files |

## Builtins

`libclang_rt.osx.a` has only the functions that libSystem does not
have: the `@available` checks (`__isPlatformVersionAtLeast`) and the
atomic library functions. The configuration files link it.
`scripts/build-builtins-macosx.sh` makes it (`ARCH=macos11`).

The Intel Mac OS X 10.4 builtins (sysroot `macosx10.4`) have the same
file name. If you copy the two into the resource folder of clang, join
them first. `llvm-lipo -create` does not read universal files, thus get
the two parts of the macOS 11 file first:

    m=macos11/lib/darwin/libclang_rt.osx.a
    llvm-lipo $m -thin x86_64 -output x86_64.a
    llvm-lipo $m -thin arm64 -output arm64.a
    llvm-lipo -create x86_64.a arm64.a \
      macosx10.4/lib/darwin/libclang_rt.osx.a -output libclang_rt.osx.a

## Tests

The smoke test of clang-retro/toolchain (`packaging/smoke-test.sh`) builds C, C++ and
Objective-C programs with each configuration file. It makes sure that
each program has the correct processors, and that the arm64 part has a
signature. No emulator runs macOS programs, thus the test does not run
them.

## Limits

The SDK has the interfaces of Mac OS X 10.5 to 10.8 with the 64-bit
changes, the libraries of 10.14, and the additions of macOS 11 that
[docs/macos11.md of macosx-sdk](https://github.com/clang-retro/macosx-sdk/blob/main/docs/macos11.md)
lists. Interfaces that only later releases have are not in it.
