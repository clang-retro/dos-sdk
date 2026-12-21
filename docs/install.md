# Installing

You can install the DOS SDK in three ways:

- With the install script. The script installs the compiler and the
  sysroots on a Linux x86_64 computer.
- With the Docker image. The image contains the compiler and the
  sysroots. It operates on all computers that operate Docker.
- With the full toolchain package. The package contains the compiler and
  all of the sysroots.

## Use the install script

1. Make sure that `curl`, `tar` and `xz` are on your computer.
2. Run this command:

       curl -fsSL https://clang-retro.github.io/install.sh | sh -s -- dos

3. Add the compiler to `PATH`:

       export PATH="$HOME/.local/opt/clang-retro/bin:$PATH"

4. Compile a program:

       clang --config=dos.cfg -Os hello.c -o hello.exe

The script puts the files in these directories:

| Directory | Contents |
| --- | --- |
| `~/.local/opt/clang-retro/bin` | `clang`, the linkers, the LLVM tools and the `--config` files |
| `~/.local/opt/clang-retro/lib/clang` | The headers of clang |
| `~/.local/opt/clang-retro/i8086-msdos` | The 16-bit DOS sysroot |
| `~/.local/opt/clang-retro/i386-msdos` | The 32-bit DOS sysroot |
| `~/.local/opt/clang-retro/share/clang-retro` | Tools, examples and documents |

If you run the script as `root`, the script uses `/opt/clang-retro`.

The script accepts these options. Put them after `sh -s --`:

| Option | Function |
| --- | --- |
| `-p DIR` | Install in `DIR` |
| `-t TAG` | Install the release `TAG`, for example `v0.2.0`. The default is `nightly`. |
| `-l` | Show the names of the targets, and stop |

You can name more than one target, for example `dos atari`. The
name `all` installs all of the sysroots. When you run the script again,
it adds the sysroots that you name. It replaces a sysroot that you have
already. It downloads the compiler again only if the release has a
different compiler.

The script gets the compiler from the
[toolchain release](https://github.com/clang-retro/toolchain/releases).
It gets each sysroot from the release of the SDK repository that owns it,
for example `i8086-msdos` from the dos-sdk release. Refer to
[Installing](https://clang-retro.github.io/toolchain/install/) on the
toolchain site.

The script compares each file with the `SHA256SUMS` file of the release
that has the file. If a file is not correct, the script stops and does
not install it.

## Use the Docker image

1. Get the image:

       docker pull ghcr.io/clang-retro/dos

2. Compile a program in the current directory:

       docker run --rm -v "$PWD:/src" ghcr.io/clang-retro/dos clang -Os hello.c -o hello.exe

The image has these tags:

| Tag | Contents |
| --- | --- |
| `nightly` | The nightly release. The project makes it again each night. |
| `latest` | The most recent numbered release. If there is no numbered release, `latest` is the nightly release. You get this tag when you do not write a tag. |
| `v0.2.0` (for example) | The release `v0.2.0` |

The compiler is in `/opt/clang-retro`. The image uses `/src` as the
working directory. The image compiles for DOS when you do not give a
`--config` option. The image runs the command as the owner of
`/src`, thus you own the output files.

The images for this SDK are `ghcr.io/clang-retro/dos`. The image
`ghcr.io/clang-retro/toolchain` contains all of the sysroots.

## Use the full toolchain package

Download `clang-retro-linux-x86_64.tar.xz` or
`clang-retro-windows-x86_64.zip` from the
[releases of toolchain](https://github.com/clang-retro/toolchain/releases).
Extract it in a directory, then add its `bin` directory to `PATH`.

The `i8086-msdos` and `i386-msdos` sysroots alone are in the
[releases of dos-sdk](https://github.com/clang-retro/dos-sdk/releases), as
`clang-retro-sysroot-NAME.tar.xz`. The install script gets them from there.

## Targets

The install script and the Docker images know these targets:

| Target | Sysroots | Systems | No `--config` in the image |
| --- | --- | --- | --- |
| `dos` | i8086-msdos, i386-msdos | MS-DOS, 16-bit and 32-bit | yes |
| `win16` | i8086-msdos | Windows 1.x, 2.x and 3.x | no |
| `win32` | sysroots/win9x-msvcrt, win9x-crtdll, win2k-xp, win32-picolibc, win-vista, win-vista-x64, winxp-x64, win-arm64, win-armv7, win-mips | Win32s, Windows NT 3.1 to 11, XP x64, Server 2003 x64 and 95, 98, ME, Windows on ARM | no |
| `amiga` | m68k-amigaos | AmigaOS 1.3 to 3.x | yes |
| `atari` | m68k-atari-tos | Atari ST, STe, TT and Falcon | yes |
| `cdi` | m68k-cdi | Philips CD-i | yes |
| `irix` | mips-sgi-irix | SGI IRIX | no |
| `solaris` | sparc-sun-solaris, i386-pc-solaris | Solaris, SPARC and x86 | no |
| `bsd` | i386-unknown-freebsd, i386-unknown-netbsd | FreeBSD and NetBSD, x86 | no |
| `sco` | i386-pc-sco | SCO UnixWare and OpenServer | yes |
| `aix` | powerpc-ibm-aix, i386-ibm-aixps2 | AIX and AIX PS/2 | no |
| `macos` | sysroots/macos-classic | Classic Mac OS, 68k and PowerPC | no |
| `macosx` | sysroots/macosx10.0, macosx10.4, macos11 | Mac OS X and macOS, also macOS 11 and later on Apple silicon ([macOS 11](mac/macos11.md)) | no |

The image of a target has the name `ghcr.io/clang-retro/TARGET`.
You can also give the name of one sysroot to the install script,
for example `m68k-atari-tos`.
