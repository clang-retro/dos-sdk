#!/bin/sh
# Build one of the package's sysroots with the clang-retro tools in BIN.
#
#   packaging/build-sysroot.sh NAME OUTPUT
#
#   NAME            i8086-msdos     DOS and Win16, every memory model
#                   i386-msdos      32-bit DOS (LE programs with the DOS/32A
#                                   extender as the stub), with libc++
#                   win9x-msvcrt    95/98/ME and NT 4.0 (msvcrt.dll), libunicows
#                   win9x-crtdll    NT 3.x, Win32s and bare 95 (crtdll.dll)
#                   win2k-xp        2000/XP with libc++, libc++abi, libunwind
#                   win32-picolibc  95/98/ME and NT 3.1 on, picolibc as the C
#                                   library (no C runtime DLL), libc++
#                   win-vista       Vista to 11, 32-bit, with libc++
#                   win-vista-x64   the same, 64-bit
#                   winxp-x64       XP x64 and Server 2003 x64, with libc++
#                   win-arm64       Windows 10 and 11 on ARM (ARM64)
#                   win-armv7       Windows RT and Windows 10 ARM32 (ARMv7)
#                   win-mips        Windows NT 3.1 to 4.0 on MIPS (C only)
#                   win-ppc         Windows NT 4.0 on PowerPC (C only)
#                   win-alpha       Windows NT 3.1 to 4.0 on the Alpha (C only)
#                   m68k-amigaos    AmigaOS 1.3 to 3.x, every 68k CPU
#                   m68k-atari-tos  Atari ST, STe, TT and Falcon (TOS, GEM)
#                   m68k-cdi        Philips CD-i (CD-RTOS, OS-9/68K) program
#                                   modules
#                   mips-sgi-irix   SGI IRIX 5.3 and 6.x, static programs, in
#                                   the o32, n32 and 64 ABIs
#                   sparc-sun-solaris  Solaris 2.5 to 11.4, 32-bit SPARC
#                   i386-pc-solaris    Solaris 2.5 to 11.4, 32-bit x86
#                   i386-unknown-freebsd  FreeBSD 3.0 and later, 32-bit x86
#                   i386-unknown-netbsd   NetBSD 1.5 and later, 32-bit x86
#                   i386-pc-sco     SCO UnixWare 2 and later and OpenServer 5
#                                   and later, 32-bit x86
#                   powerpc-ibm-aix AIX 4.1 and later, 32-bit PowerPC
#                   i386-ibm-aixps2 AIX PS/2 1.1 to 1.3, 32-bit x86
#                                   (each of the IRIX, Solaris, BSD, SCO and AIX
#                                   sysroots has libc++, libc++abi and libunwind)
#                   macosx10.4      Mac OS X 10.4 and later, PowerPC and
#                                   Intel: the SDK of macosx-sdk
#                                   (MacOSX10.4.sdk), and fat libc++,
#                                   libc++abi, libunwind and the builtins
#                                   (lib/darwin) built against it. No
#                                   closed-source file from Apple is in it.
#                   macosx10.0      Mac OS X 10.0 and later, PowerPC: the
#                                   SDK of macosx-sdk (MacOSX10.0.sdk) with
#                                   libc99 in its usr/local, and libc++,
#                                   libc++abi, libunwind and the builtins
#                                   built against it. No closed-source file
#                                   from Apple is in it.
#                   macos11         macOS 11 and later, x86_64 and arm64:
#                                   the clean-room SDK that macosx-sdk's
#                                   tools/make-macos11.py makes from its
#                                   10.5 and 10.8 sysroots (MacOSX11.sdk: headers,
#                                   libc++ headers and .tbd stubs), and the
#                                   builtins (lib/darwin, x86_64 and arm64).
#                                   Use it with macos11*.cfg, or with clang
#                                   18 or later and ld64.lld.
#                                   No closed-source file from Apple is in
#                                   it.
#                   macos-classic   classic Mac OS, System 6 to Mac OS 9,
#                                   68k and PowerPC: the sysroot of mac-sdk
#                                   (Toolbox headers, picolibc and the Mac
#                                   layer, the builtins, libstdc++ and
#                                   libunwind, macapp.py and the linkers).
#                                   No file from Apple is in it.
#   OUTPUT          the sysroot directory
#   BIN             directory with clang, llvm-ar and so on (and jwlink)
#   LLVM_SRC        clang-retro/llvm checkout
#   DOS32A_ZIP      dos32a-735-bin.zip, the DOS/32A extender (i386-msdos)
#   PICOLIBC_SRC    clang-retro/picolibc checkout (i8086-msdos, m68k-amigaos,
#                   m68k-atari-tos, m68k-cdi, macos-classic, mips-sgi-irix, the Solaris ones,
#                   win32-picolibc)
#   AMIGA_SDK       clang-retro/amiga-sdk checkout (m68k-amigaos)
#   ATARI_SDK       clang-retro/atari-sdk checkout (m68k-atari-tos)
#   CDI_SDK         clang-retro/cdi-sdk checkout (m68k-cdi)
#   UNIX_SDK        clang-retro/unix-sdk checkout (mips-sgi-irix, Solaris,
#                   FreeBSD, NetBSD)
#   SCO_SDK         clang-retro/sco-sdk checkout (i386-pc-sco)
#   AIX_SDK         clang-retro/aix-sdk checkout (powerpc-ibm-aix,
#                   i386-ibm-aixps2)
#   CONSOLEUI       clang-retro/consoleui checkout (i8086-msdos: the graphics
#                   and text-mode libraries and Turbo Vision)
#   TVISION_SRC     magiblot/tvision checkout (i8086-msdos, optional; when it
#                   is not set, consoleui gets the commit it needs)
#   WIN16_SDK       clang-retro/win16-sdk checkout (i8086-msdos: Windows 1.x-3.x)
#   WIN32_SDK       clang-retro/win32-sdk checkout (the Windows sysroots, which
#                   its build-sysroot.sh builds)
#   MINGW_SRC       mingw-w64 checkout (the Windows sysroots)
#   GCC_SRC         unpacked GCC release (optional; the Windows sysroots and
#                   macos-classic get libstdc++ from it, see win32-sdk's docs/libstdcxx.md)
#   LIBUNICOWS_SRC  unpacked libunicows-1.1.2-src.tar.gz (win9x-msvcrt)
#   MACOSX_SDK      clang-retro/macosx-sdk checkout (macosx10.4, macosx10.0,
#                   macos11),
#                   with the cctools of scripts/build-cctools-ppc.sh on PATH.
#                   macosx10.0 also needs PICOLIBC_SRC (for libc99).
#   MAC_SDK         clang-retro/mac-sdk checkout (macos-classic); GCC_SRC
#                   gives it libstdc++
#   WORK            build directory (default: ./build-sysroot-NAME)
set -e
name=${1:?usage: build-sysroot.sh NAME OUTPUT} out=${2:?}
: "${BIN:?set BIN}" "${LLVM_SRC:?set LLVM_SRC}"
sdk=$(cd "$(dirname "$0")/.." && pwd)
WORK=${WORK:-$PWD/build-sysroot-$name}
mkdir -p "$out" "$WORK"
SYSROOT=$(cd "$out" && pwd) WORK=$(cd "$WORK" && pwd)
export BIN LLVM_SRC SYSROOT WORK
# The scripts find JWlink next to clang, and llvm-ar and the rest on PATH.
PATH=$BIN:$PATH
export PATH
case $name in
i8086-msdos)
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${WIN16_SDK:?set WIN16_SDK}" "${CONSOLEUI:?set CONSOLEUI}"
  export PICOLIBC_SRC WIN16_SDK CONSOLEUI MSDOS_LD=${MSDOS_LD:-$BIN/jwlink}
  sh "$sdk/scripts/build-sysroot.sh"
  ;;
i386-msdos)
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${DOS32A_ZIP:?set DOS32A_ZIP}"
  export PICOLIBC_SRC DOS32A_ZIP SYSROOT
  sh "$sdk/scripts/build-sysroot-dos32.sh"
  ;;
win9x-msvcrt|win9x-crtdll|win2k-xp|win32-picolibc|win-vista|win-vista-x64|winxp-x64|win-arm64|win-armv7|win-mips|win-ppc|win-alpha)
  : "${WIN32_SDK:?set WIN32_SDK}" "${MINGW_SRC:?set MINGW_SRC}"
  export MINGW_SRC LIBUNICOWS_SRC PICOLIBC_SRC
  sh "$WIN32_SDK/build-sysroot.sh" "$name" "$SYSROOT"
  ;;
m68k-amigaos)
  # picolibc, the builtins, and amiga-sdk's AmigaOS headers and libamiga.a
  # (built from AROS, which amiga-sdk fetches unless AROS_SRC is set).
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${AMIGA_SDK:?set AMIGA_SDK}"
  export PICOLIBC_SRC
  sh "$AMIGA_SDK/build-sysroot.sh" "$SYSROOT"
  ;;
m68k-atari-tos)
  # picolibc, the builtins, and atari-sdk's free TOS and GEM headers and
  # libgem. Everything in it is redistributable.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${ATARI_SDK:?set ATARI_SDK}"
  export PICOLIBC_SRC
  sh "$ATARI_SDK/build-sysroot.sh" "$SYSROOT"
  ;;
m68k-cdi)
  # picolibc with its OS-9 layer, the builtins, and cdi-sdk's clean-room
  # OS-9 headers and libcdi. Nothing from Philips or Microware is in it.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${CDI_SDK:?set CDI_SDK}"
  export PICOLIBC_SRC
  sh "$CDI_SDK/build-sysroot.sh" "$SYSROOT"
  ;;
mips-sgi-irix)
  # picolibc with its IRIX layer and the builtins, for each ABI, from
  # unix-sdk. Nothing from IRIX is in it.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${UNIX_SDK:?set UNIX_SDK}"
  export PICOLIBC_SRC
  sh "$UNIX_SDK/irix/build-sysroot.sh" "$SYSROOT"
  ;;
sparc-sun-solaris)
  # picolibc with its Solaris layer and the builtins, for SPARC V8, from
  # unix-sdk. Nothing from Solaris is in it.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${UNIX_SDK:?set UNIX_SDK}"
  export PICOLIBC_SRC
  sh "$UNIX_SDK/solaris/build-sysroot.sh" "$SYSROOT"
  ;;
i386-pc-solaris)
  # The same for x86, built for the i486.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${UNIX_SDK:?set UNIX_SDK}"
  export PICOLIBC_SRC
  ARCH=i386 sh "$UNIX_SDK/solaris/build-sysroot.sh" "$SYSROOT"
  ;;
i386-unknown-freebsd)
  # picolibc with its BSD layer and the builtins, for the i486, from
  # unix-sdk. Nothing from FreeBSD is in it.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${UNIX_SDK:?set UNIX_SDK}"
  export PICOLIBC_SRC
  sh "$UNIX_SDK/bsd/build-sysroot.sh" "$SYSROOT"
  ;;
i386-unknown-netbsd)
  # The same for NetBSD. Nothing from NetBSD is in it.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${UNIX_SDK:?set UNIX_SDK}"
  export PICOLIBC_SRC
  BSD=netbsd sh "$UNIX_SDK/bsd/build-sysroot.sh" "$SYSROOT"
  ;;
i386-pc-sco)
  # picolibc with its SCO layer and the builtins, for the i386, from
  # sco-sdk. Nothing from SCO is in it.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${SCO_SDK:?set SCO_SDK}"
  export PICOLIBC_SRC
  sh "$SCO_SDK/build-sysroot.sh" "$SYSROOT"
  ;;
powerpc-ibm-aix)
  # picolibc with its AIX layer and the builtins, for the PowerPC 601,
  # from aix-sdk, linked with xcoff-ld. Nothing from IBM is in it.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${AIX_SDK:?set AIX_SDK}"
  export PICOLIBC_SRC
  sh "$AIX_SDK/build-sysroot.sh" "$SYSROOT"
  ;;
i386-ibm-aixps2)
  # picolibc with its AIX PS/2 layer and the builtins, for the i386, from
  # aix-sdk, linked with ld.lld and turned into COFF by llvm-elf2coff.
  # Nothing from IBM is in it.
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${AIX_SDK:?set AIX_SDK}"
  export PICOLIBC_SRC
  sh "$AIX_SDK/build-sysroot-ps2.sh" "$SYSROOT"
  ;;
macosx10.4)
  # The SDK (stub libraries, start files and headers) comes from
  # macosx-sdk. The runtime is built against it and goes next to it.
  : "${MACOSX_SDK:?set MACOSX_SDK}"
  OUT=$WORK/macosx-sdk sh "$MACOSX_SDK/build-sysroot.sh" 10.4
  SDK=$WORK/macosx-sdk/macosx10.4 PREFIX=$SYSROOT sh "$sdk/scripts/build-runtime-macosx.sh"
  cp -R "$WORK/macosx-sdk/macosx10.4" "$SYSROOT/MacOSX10.4.sdk"
  ;;
macosx10.0)
  # The SDK of macosx-sdk, with the C99 functions that 10.0 to 10.2 lack
  # (libc99.a and its headers in usr/local). The runtime is built against
  # it and goes next to it.
  : "${MACOSX_SDK:?set MACOSX_SDK}" "${PICOLIBC_SRC:?set PICOLIBC_SRC}"
  OUT=$WORK/macosx-sdk sh "$MACOSX_SDK/build-sysroot.sh" 10.0
  SYSROOT=$WORK/macosx-sdk/macosx10.0 OSX_VERSION=10.0 WORK=$WORK/c99 \
    sh "$sdk/scripts/build-c99-macosx.sh"
  SDK=$WORK/macosx-sdk/macosx10.0 PREFIX=$SYSROOT OSX_VERSION=10.0 \
    sh "$sdk/scripts/build-runtime-macosx.sh"
  cp -R "$WORK/macosx-sdk/macosx10.0" "$SYSROOT/MacOSX10.0.sdk"
  ;;
macos11)
  # The 10.5 and 10.8 sysroots of macosx-sdk, then the macOS 11 sysroot
  # that make-macos11.py makes from their headers. From 10.8 it takes
  # the frameworks of 10.6 to 10.8 (AVFoundation and others). The script
  # gets the libc++ headers of LLVM 18.1.8 with git.
  : "${MACOSX_SDK:?set MACOSX_SDK}"
  OUT=$WORK/macosx-sdk sh "$MACOSX_SDK/build-sysroot.sh" 10.5 10.8
  python3 "$MACOSX_SDK/tools/make-macos11.py" "$WORK/macosx-sdk/macosx10.5" "$SYSROOT/MacOSX11.sdk" \
    "$WORK/macosx-sdk/macosx10.8"
  # make-macos11.py copies only the files with a dot in the name. The
  # licenses go with the sysroot, LICENSE also.
  cp -R "$WORK/macosx-sdk/macosx10.5/usr/share/licenses/." "$SYSROOT/MacOSX11.sdk/usr/share/licenses/"
  # The builtins that libSystem does not have (@available and the atomic
  # library functions), for x86_64 and arm64. The macos11*.cfg files link
  # lib/darwin/libclang_rt.osx.a.
  ARCH=macos11 SDK=$SYSROOT/MacOSX11.sdk WORK=$WORK/builtins DEST=$SYSROOT/lib/darwin \
    sh "$sdk/scripts/build-builtins-macosx.sh"
  ;;
macos-classic)
  # mac-sdk builds the libraries and copies them, the headers and its
  # tools to the sysroot. Then it tests the sysroot: it builds programs
  # with the sysroot only and runs them in its CPU emulators (when the
  # unicorn Python package is there).
  : "${PICOLIBC_SRC:?set PICOLIBC_SRC}" "${MAC_SDK:?set MAC_SDK}"
  export PICOLIBC_SRC GCC_SRC
  CLANG=$BIN/clang TMPDIR=$WORK sh "$MAC_SDK/build-sysroot.sh" "$SYSROOT"
  CLANG=$BIN/clang TMPDIR=$WORK sh "$MAC_SDK/tests/sysroot.sh" "$SYSROOT"
  ;;
*)
  echo "unknown sysroot $name" >&2; exit 1 ;;
esac
echo "sysroot $name built in $SYSROOT"
