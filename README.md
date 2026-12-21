# clang-retro SDK

[![built with clang-retro](https://clang-retro.github.io/assets/brand/badges/built-with.svg)](https://clang-retro.github.io/)
[![target: MS-DOS](https://clang-retro.github.io/assets/brand/badges/msdos.svg)](https://clang-retro.github.io/dos-sdk/)

Completeness: 100% ([method and details](docs/completeness.md))

This repository builds the DOS sysroot for the `i8086-pc-msdos` and
`i386-pc-msdos` targets of the
[clang-retro LLVM toolchain](https://github.com/clang-retro/llvm). The
sysroot has picolibc, compiler-rt and libc++ for all memory models, from
tiny `.COM` files to huge programs. The repository also makes the
clang-retro toolchain packages, with the DOS graphics and text-mode
libraries of [consoleui](https://github.com/clang-retro/consoleui).
A package has all of the clang-retro targets in one download.

## Quick start

Install the compiler and the DOS sysroots with one command
(Linux x86_64):

```sh
curl -fsSL https://clang-retro.github.io/install.sh | sh -s -- dos
export PATH="$HOME/.local/opt/clang-retro/bin:$PATH"
clang --config=dos.cfg -Os hello.c -o hello.exe
```

Or use the Docker image (any host that runs Docker):

```sh
docker run --rm -v "$PWD:/src" ghcr.io/clang-retro/dos clang -Os hello.c -o hello.exe
```

Refer to [Installing](docs/install.md) for all of the options, and to
[Building](docs/dev/sysroot.md) to build the sysroot yourself.

To start a CMake project, use the [CMake template](https://github.com/clang-retro/cmake-template):

```sh
cmake -B build -DCLANG_RETRO_TARGET=dos
cmake --build build
```

Refer to [Start a CMake project](docs/cmake.md).

## Documentation

- [Installing](docs/install.md)
- [The toolchain package](https://clang-retro.github.io/toolchain/toolchain/), built by [clang-retro/toolchain](https://github.com/clang-retro/toolchain)
- [Choosing a memory model](docs/memory-models.md)
- [DOS programs](docs/dos/index.md)
- [32-bit DOS programs](docs/dos32.md)
- [Networking](docs/net/index.md)
- [Console and full-screen libraries](docs/graphics-and-tui.md)
- [Building a sysroot](docs/dev/sysroot.md) and [tests](docs/dev/tests.md)
- [Documentation site](https://clang-retro.github.io/dos-sdk/)

## License

The SDK is under the Apache License v2.0 with LLVM Exceptions, the
license of the LLVM Project.
Refer to [LICENSE](LICENSE) and [docs/license.md](docs/license.md).
