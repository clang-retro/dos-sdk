#!/bin/sh
# Put a clang-retro package together.
#
#   packaging/assemble.sh HOST OUTDIR
#
#   HOST          linux or windows
#   OUTDIR        the package directory (replaced)
#   LLVM_PREFIX   the install directory from build-llvm.sh for HOST
#   JWLINK        jwlink (or jwlink.exe) for HOST
#   WIDL_DIR      widl, midl and tlbimport for HOST, from build-widl.sh
#                 (optional)
#   SYSROOTS      directory with the sysroots from build-sysroot.sh, one
#                 subdirectory per name
#   LLVM_SRC      clang-retro/llvm checkout (licence)
#   PICOLIBC_SRC  clang-retro/picolibc checkout (README, licence)
#   JWLINK_SRC    clang-retro/jwlink checkout (licence)
#   WIN16_SDK     clang-retro/win16-sdk checkout (config files, tools, README)
#   WIN32_SDK     clang-retro/win32-sdk checkout (config files, tools, README)
#   AMIGA_SDK     clang-retro/amiga-sdk checkout (NDK installer, examples, README)
#   ATARI_SDK     clang-retro/atari-sdk checkout (Hatari runner, examples, README)
#   CDI_SDK       clang-retro/cdi-sdk checkout (os9run, examples, README);
#                 optional, with the m68k-cdi sysroot
#   UNIX_SDK      clang-retro/unix-sdk checkout (IRIX examples, qemu-irix and
#                 import scripts, README); optional, with the mips-sgi-irix
#                 sysroot
#   SCO_SDK       clang-retro/sco-sdk checkout (scorun, examples, README);
#                 optional, with the i386-pc-sco sysroot
#   AIX_SDK       clang-retro/aix-sdk checkout (aixrun, examples, README);
#                 optional, with the powerpc-ibm-aix and i386-ibm-aixps2
#                 sysroots
#   CONSOLEUI     clang-retro/consoleui checkout (the <graph.h> test for
#                 the smoke test); optional
#   BRANCHES      optional: BRANCHES.txt to include
set -e
host=${1:?usage: assemble.sh linux|windows OUTDIR} out=${2:?}
: "${LLVM_PREFIX:?}" "${JWLINK:?}" "${SYSROOTS:?}" "${LLVM_SRC:?}" \
  "${PICOLIBC_SRC:?}" "${JWLINK_SRC:?}" "${WIN16_SDK:?}" "${WIN32_SDK:?}" \
  "${AMIGA_SDK:?}" "${ATARI_SDK:?}"
here=$(cd "$(dirname "$0")" && pwd)
sdk=$(cd "$here/.." && pwd)
inst=$LLVM_PREFIX
x=; [ "$host" = windows ] && x=.exe
rm -rf "$out"
mkdir -p "$out/bin" "$out/lib" "$out/sysroots" "$out/share/clang-retro/docs" \
  "$out/share/licenses"

keep="clang clang++ clang-cpp clang-cl clang-format clang-scan-deps lld ld.lld
 lld-link ld64.lld llvm-lipo llvm-install-name-tool llvm-otool llvm-ar llvm-ranlib llvm-nm llvm-objcopy llvm-objdump llvm-strip
 llvm-size llvm-readobj llvm-readelf llvm-rc llvm-windres llvm-dlltool llvm-lib
 llvm-cxxfilt llvm-strings llvm-symbolizer llvm-ml llvm-elf2hunk
 llvm-elf2tos llvm-elf2os9 llvm-elf2coff llvm-exe2cmd llvm-mlb xcoff-ld"
for t in $keep; do
  if [ -e "$inst/bin/$t$x" ] || [ -L "$inst/bin/$t$x" ]; then
    if [ -n "$x" ]; then
      cp -L "$inst/bin/$t$x" "$out/bin/"   # Windows has no symbolic links
    else
      cp -P "$inst/bin/$t$x" "$out/bin/"
    fi
  else
    echo "warning: $t$x is not in $inst/bin" >&2
  fi
done
# On Linux clang is a link to clang-<major>.
if [ -z "$x" ]; then
  for f in "$inst"/bin/clang-[0-9]*; do
    if [ -e "$f" ]; then cp -P "$f" "$out/bin/"; fi
  done
fi
cp -R "$inst/lib/clang" "$out/lib/"
cp "$JWLINK" "$out/bin/jwlink$x"
chmod +x "$out/bin/jwlink$x"
# The IDL compiler: widl, and midl, which takes MIDL's options and runs it;
# and tlbimport, which clang runs for #import of a type library.
if [ -n "${WIDL_DIR:-}" ]; then
  cp "$WIDL_DIR/widl$x" "$WIDL_DIR/midl$x" "$WIDL_DIR/tlbimport$x" "$out/bin/"
  mkdir -p "$out/share/licenses/widl"
  cp "$WIDL_DIR/widl-NOTICE.txt" "$WIDL_DIR/widl-LGPL-2.1.txt" "$out/share/licenses/widl/"
else
  echo "warning: no WIDL_DIR, so no widl or midl" >&2
fi
cp "$here"/cfg/*.cfg "$WIN16_SDK"/cfg/*.cfg "$WIN32_SDK"/cfg/*.cfg "$out/bin/"

cp -R "$SYSROOTS/i8086-msdos" "$out/i8086-msdos"
# 32-bit DOS: the sysroot next to bin, with the DOS/32A extender in it.
cp -R "$SYSROOTS/i386-msdos" "$out/i386-msdos"
cp "$SYSROOTS/i386-msdos/share/licenses/DOS32A-license.txt" "$out/share/licenses/"
# The driver looks for the AmigaOS sysroot next to bin, as for DOS.
cp -R "$SYSROOTS/m68k-amigaos" "$out/m68k-amigaos"
cp -R "$SYSROOTS/m68k-atari-tos" "$out/m68k-atari-tos"
# The driver looks for the CD-i sysroot next to bin too.
cdi=
if [ -n "${CDI_SDK:-}" ] && [ -d "$SYSROOTS/m68k-cdi" ]; then cdi=1; fi
if [ -n "$cdi" ]; then cp -R "$SYSROOTS/m68k-cdi" "$out/m68k-cdi"; fi
irix=
if [ -n "${UNIX_SDK:-}" ] && [ -d "$SYSROOTS/mips-sgi-irix" ]; then irix=1; fi
if [ -n "$irix" ]; then cp -R "$SYSROOTS/mips-sgi-irix" "$out/mips-sgi-irix"; fi
solaris=
bsd=
for b in freebsd netbsd; do
  if [ -n "${UNIX_SDK:-}" ] && [ -d "$SYSROOTS/i386-unknown-$b" ]; then
    bsd=1; cp -R "$SYSROOTS/i386-unknown-$b" "$out/i386-unknown-$b"
  fi
done
sco=
if [ -n "${SCO_SDK:-}" ] && [ -d "$SYSROOTS/i386-pc-sco" ]; then
  sco=1; cp -R "$SYSROOTS/i386-pc-sco" "$out/i386-pc-sco"
fi
aix=
if [ -n "${AIX_SDK:-}" ] && [ -d "$SYSROOTS/powerpc-ibm-aix" ]; then
  aix=1; cp -R "$SYSROOTS/powerpc-ibm-aix" "$out/powerpc-ibm-aix"
fi
aixps2=
if [ -n "${AIX_SDK:-}" ] && [ -d "$SYSROOTS/i386-ibm-aixps2" ]; then
  aixps2=1; cp -R "$SYSROOTS/i386-ibm-aixps2" "$out/i386-ibm-aixps2"
fi
if [ -n "${UNIX_SDK:-}" ]; then
  for t in sparc-sun-solaris i386-pc-solaris; do
    if [ -d "$SYSROOTS/$t" ]; then solaris=1; cp -R "$SYSROOTS/$t" "$out/$t"; fi
  done
fi
for s in win9x-msvcrt win9x-crtdll win2k-xp win32-picolibc win-vista win-vista-x64 winxp-x64 \
    win-arm64 win-armv7; do
  cp -R "$SYSROOTS/$s" "$out/sysroots/"
done
# Windows NT on MIPS (C only), when win32-sdk has it.
if [ -d "$SYSROOTS/win-mips" ]; then
  cp -R "$SYSROOTS/win-mips" "$out/sysroots/"
else
  rm -f "$out/bin/nt4-mips.cfg"
fi
# Windows NT on PowerPC, when the sysroot was built.
if [ -d "$SYSROOTS/win-ppc" ]; then cp -R "$SYSROOTS/win-ppc" "$out/sysroots/"; fi
# Windows NT on the Alpha, when the sysroot was built.
if [ -d "$SYSROOTS/win-alpha" ]; then
  cp -R "$SYSROOTS/win-alpha" "$out/sysroots/"
else
  rm -f "$out/bin/nt4-alpha.cfg"
fi

cp "$WIN16_SDK/tools/ne-check.py" "$WIN16_SDK/tools/win16-imports.py" \
  "$WIN32_SDK/tools/check-imports.py" "$WIN32_SDK/tools/msvcrt-versions.txt" \
  "$WIN32_SDK/scripts/build-modern-sysroot.sh" "$out/share/clang-retro/"
# Kernel-mode drivers (win32-sdk's *-ddk.cfg), SCSI miniports and VxDs: the
# checkers' data, the source of libntseh.a (_except_handler3) for
# build-modern-sysroot.sh, the signing tool, the linker for VxDs and the test
# driver and VxD, and mapsym.py (.SYM files for WDEB386 and SoftICE).
for f in tools/kernel-versions.txt tools/wdm9x-exports.txt \
    tools/scsiport9x-exports.txt tools/mapsym.py \
    scripts/fix-ddk-headers.sh kernel/except3.S tools/drvsign.py \
    tools/vxd-link.py tools/vxd-check.py; do
  if [ -f "$WIN32_SDK/$f" ]; then cp "$WIN32_SDK/$f" "$out/share/clang-retro/"; fi
done
if [ -d "$WIN32_SDK/tests/ddk" ]; then cp -R "$WIN32_SDK/tests/ddk" "$out/share/clang-retro/ddk"; fi
# The DDK headers mingw-w64 lacks (hidport.h, 1394.h ...), which
# fix-ddk-headers.sh copies into a sysroot from ddk-include next to it.
if [ -d "$WIN32_SDK/kernel/include" ]; then cp -R "$WIN32_SDK/kernel/include" "$out/share/clang-retro/ddk-include"; fi
if [ -d "$WIN32_SDK/vxd" ]; then cp -R "$WIN32_SDK/vxd" "$out/share/clang-retro/vxd"; fi
# Makes sysroots from the user's own copies of Microsoft's SDKs and DDKs.
if [ -f "$WIN32_SDK/tools/import-ms-sdk.py" ]; then
  cp "$WIN32_SDK/tools/import-ms-sdk.py" "$WIN32_SDK/tools/ms_oldlib.py" \
    "$WIN32_SDK/tools/ms-intrin-shim.h" "$out/share/clang-retro/"
  # It converts the Windows 3.1 DDK's MASM include files with inc2h.py.
  if [ -f "$WIN32_SDK/tools/inc2h.py" ]; then
    cp "$WIN32_SDK/tools/inc2h.py" "$out/share/clang-retro/"
  fi
  cp -R "$WIN32_SDK/tests/ms-sdk" "$out/share/clang-retro/ms-sdk"
fi
# amiga-ndk.py can install Hyperion's NDK headers into ../../m68k-amigaos
# from here, in place of the SDK's own.
cp "$AMIGA_SDK/tools/amiga-ndk.py" "$AMIGA_SDK/tools/lha.py" \
  "$AMIGA_SDK/tools/fd2stub.py" "$out/share/clang-retro/"
# The link library helpers, which amiga-ndk.py builds into its libamiga.a.
if [ -d "$AMIGA_SDK/os/alib" ]; then
  cp -R "$AMIGA_SDK/os/alib" "$out/share/clang-retro/alib"
fi
mkdir -p "$out/share/clang-retro/amiga-examples"
cp "$AMIGA_SDK"/examples/*.c "$AMIGA_SDK"/examples/*.cpp "$out/share/clang-retro/amiga-examples/"
mkdir -p "$out/share/clang-retro/atari-examples"
cp "$ATARI_SDK"/examples/*.c "$ATARI_SDK"/examples/*.cpp "$out/share/clang-retro/atari-examples/"
cp "$ATARI_SDK/tools/hatari-run.sh" "$out/share/clang-retro/"
if [ -n "$irix" ]; then
  mkdir -p "$out/share/clang-retro/irix-examples"
  cp "$UNIX_SDK"/irix/examples/*.c "$out/share/clang-retro/irix-examples/"
  cp "$UNIX_SDK/irix/tools/build-qemu-irix.sh" "$UNIX_SDK/irix/tools/import-irix.sh" \
    "$out/share/clang-retro/"
  cp "$UNIX_SDK/irix/README.md" "$out/share/clang-retro/docs/irix-README.md"
fi
if [ -n "$solaris" ]; then
  mkdir -p "$out/share/clang-retro/solaris-examples"
  cp "$UNIX_SDK"/solaris/examples/*.c "$out/share/clang-retro/solaris-examples/"
  cp "$UNIX_SDK/solaris/README.md" "$out/share/clang-retro/docs/solaris-README.md"
fi
cp "$sdk/README.md" "$out/share/clang-retro/docs/dos-sdk-README.md"
cp "$WIN16_SDK/README.md" "$out/share/clang-retro/docs/win16-README.md"
cp "$WIN32_SDK/README.md" "$out/share/clang-retro/docs/win32-README.md"
cp "$AMIGA_SDK/README.md" "$out/share/clang-retro/docs/amiga-README.md"
cp "$ATARI_SDK/README.md" "$out/share/clang-retro/docs/atari-README.md"
cp "$sdk/docs/memory-models.md" "$out/share/clang-retro/docs/"
# The READMEs are short summaries. Copy the full documentation (the
# Markdown pages of docs/) of an SDK checkout into docs/NAME/.
copy_docs() {
  [ -d "$2/docs" ] || return 0
  mkdir -p "$out/share/clang-retro/docs/$1"
  (cd "$2/docs" && find . -name '*.md' | tar -cf - -T -) |
    tar -C "$out/share/clang-retro/docs/$1" -xf -
}
copy_docs dos-sdk "$sdk"
copy_docs win16 "$WIN16_SDK"
copy_docs win32 "$WIN32_SDK"
copy_docs amiga "$AMIGA_SDK"
copy_docs atari "$ATARI_SDK"
if [ -n "$bsd" ]; then
  mkdir -p "$out/share/clang-retro/bsd-examples"
  cp "$UNIX_SDK"/bsd/examples/*.c "$out/share/clang-retro/bsd-examples/"
  cp "$UNIX_SDK/bsd/tools/bsdrun.c" "$out/share/clang-retro/"
  cp "$UNIX_SDK/bsd/README.md" "$out/share/clang-retro/docs/bsd-README.md"
fi
if [ -n "$cdi" ]; then
  mkdir -p "$out/share/clang-retro/cdi-examples"
  cp "$CDI_SDK"/examples/*.c "$out/share/clang-retro/cdi-examples/"
  cp "$CDI_SDK/tools/os9run.py" "$out/share/clang-retro/"
  cp "$CDI_SDK/README.md" "$out/share/clang-retro/docs/cdi-README.md"
  copy_docs cdi "$CDI_SDK"
fi
if [ -n "$sco" ]; then
  mkdir -p "$out/share/clang-retro/sco-examples"
  cp "$SCO_SDK"/examples/*.c "$out/share/clang-retro/sco-examples/"
  cp "$SCO_SDK/tools/scorun.c" "$out/share/clang-retro/"
  cp "$SCO_SDK/README.md" "$out/share/clang-retro/docs/sco-README.md"
  copy_docs sco "$SCO_SDK"
fi
if [ -n "$aix" ]; then
  mkdir -p "$out/share/clang-retro/aix-examples"
  cp "$AIX_SDK"/examples/*.c "$out/share/clang-retro/aix-examples/"
  cp "$AIX_SDK/tools/aixrun.c" "$out/share/clang-retro/"
  cp "$AIX_SDK/README.md" "$out/share/clang-retro/docs/aix-README.md"
  copy_docs aix "$AIX_SDK"
fi
if [ -n "$aixps2" ]; then
  cp "$AIX_SDK/tools/aixps2run.c" "$out/share/clang-retro/"
  if [ -z "$aix" ]; then
    mkdir -p "$out/share/clang-retro/aix-examples"
    cp "$AIX_SDK"/examples/*.c "$out/share/clang-retro/aix-examples/"
    cp "$AIX_SDK/README.md" "$out/share/clang-retro/docs/aix-README.md"
    copy_docs aix "$AIX_SDK"
  fi
fi
for os in msdos amigaos tos os9 irix solaris bsd sco aix aixps2; do
  if [ -f "$PICOLIBC_SRC/libos/$os/README.md" ]; then
    cp "$PICOLIBC_SRC/libos/$os/README.md" \
      "$out/share/clang-retro/docs/picolibc-$os-README.md"
  fi
done

cp -R "$here/examples" "$out/examples"
cp "$here/smoke-test.sh" "$here/README.md" "$out/"
# DOSBox runs the 32-bit DOS programs: the runner and the tests.
cp "$here/dosbox-run.sh" "$out/share/clang-retro/"
mkdir -p "$out/share/clang-retro/dos32-tests"
cp "$sdk"/tests/dos32/* "$out/share/clang-retro/dos32-tests/"
# The tests of the DOS headers of the old compilers: <process.h>, <dir.h>,
# <bios.h>, the DOS calls and the library extensions in emu2, and <graph.h>
# (from consoleui) in DOSBox.
mkdir -p "$out/share/clang-retro/dos-tests"
cp "$sdk/tests/libc/dosapi.c" "$sdk/tests/libc/dosext.c" "$sdk/tests/libc/libext.c" \
  "$sdk/tests/dos/memext.c" "$sdk/tests/libc/fdops.c" "$sdk/tests/net/loopback.c" "$sdk/tests/net/watt.c" \
  "$out/share/clang-retro/dos-tests/"
if [ -n "${CONSOLEUI:-}" ]; then
  cp "$CONSOLEUI/tests/msgraph.c" "$out/share/clang-retro/dos-tests/"
fi
# Sets the extended memory limit of DOS/32A in a 32-bit program, so that
# the program can use <xms.h> and <ems.h>.
cp "$sdk/tools/dos32a-extmem.py" "$out/share/clang-retro/"
cp "$sdk/docs/dos/memory.md" "$out/share/clang-retro/docs/dos-memory.md"
cp "$sdk/docs/dos32.md" "$out/share/clang-retro/docs/"
if [ -n "${BRANCHES:-}" ]; then cp "$BRANCHES" "$out/BRANCHES.txt"; fi

cp "$sdk/LICENSE" "$out/share/licenses/dos-sdk-LICENSE"
# The Windows SDKs: their licence, and NOTICE.md, which lists their parts
# and the licence of each (every sysroot of win32-sdk carries its
# mingw-w64 notices in share/licenses too).
for s in win16-sdk:$WIN16_SDK win32-sdk:$WIN32_SDK; do
  n=${s%%:*} d=${s#*:}
  mkdir -p "$out/share/licenses/$n"
  cp "$d/LICENSE" "$out/share/licenses/$n/LICENSE"
  if [ -f "$d/NOTICE.md" ]; then cp "$d/NOTICE.md" "$out/share/licenses/$n/"; fi
done
cp "$ATARI_SDK/LICENSE" "$out/share/licenses/atari-sdk-LICENSE"
if [ -n "$irix$solaris$bsd" ]; then cp "$UNIX_SDK/LICENSE" "$out/share/licenses/unix-sdk-LICENSE"; fi
if [ -n "$cdi" ]; then cp "$CDI_SDK/LICENSE" "$out/share/licenses/cdi-sdk-LICENSE"; fi
if [ -n "$sco" ]; then cp "$SCO_SDK/LICENSE" "$out/share/licenses/sco-sdk-LICENSE"; fi
if [ -n "$aix$aixps2" ]; then cp "$AIX_SDK/LICENSE" "$out/share/licenses/aix-sdk-LICENSE"; fi
cp "$LLVM_SRC/llvm/LICENSE.TXT" "$out/share/licenses/LLVM-LICENSE.TXT"
cp "$PICOLIBC_SRC/COPYING.picolibc" "$out/share/licenses/" 2>/dev/null || true
cp "$JWLINK_SRC/Ver/license.txt" "$out/share/licenses/JWlink-OWPL.txt" 2>/dev/null || true
du -sh "$out"
