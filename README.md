# dos-sdk

[![built with clang-retro](https://clang-retro.github.io/assets/brand/badges/built-with.svg)](https://clang-retro.github.io/)
[![target: MS-DOS](https://clang-retro.github.io/assets/brand/badges/msdos.svg)](https://clang-retro.github.io/dos-sdk/)

The DOS SDK lets you make 16-bit and 32-bit DOS programs with clang from
[clang-retro/llvm](https://github.com/clang-retro/llvm). It has the C
library, the C++ library and the compiler run time for all memory
models, from small `.COM` files to large programs. It also has the
full-screen libraries of [consoleui](https://github.com/clang-retro/consoleui)
and a mouse driver for PS/2, serial and bus mice and touchpads.
You can redistribute all of its files.

Completeness: 100% ([how we measure it](docs/completeness.md))

## Get started

- [Install the compiler and the SDK](docs/install.md). One command
  installs them on Linux. A Docker image is also available.
- [Choose a memory model](docs/memory-models.md).
- [Start a CMake project](docs/cmake.md).
- [Build the sysroot yourself](docs/dev/sysroot.md).

## Documentation

- [DOS programs](docs/dos/index.md)
- [32-bit DOS programs](docs/dos32.md)
- [Networking](docs/net/index.md)
- [Mouse driver](docs/mouse/index.md)
- [Console and full-screen libraries](docs/graphics-and-tui.md)
- [The toolchain package](https://clang-retro.github.io/toolchain/toolchain/)
- [Tests](docs/dev/tests.md)
- [Documentation site](https://clang-retro.github.io/dos-sdk/)

## License

The SDK is under the Apache License v2.0 with LLVM Exceptions, the
license of the LLVM Project. Refer to [LICENSE](LICENSE) and [docs/license.md](docs/license.md).
