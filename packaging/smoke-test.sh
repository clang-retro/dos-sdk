#!/bin/sh
# Smoke test for a clang-retro package: builds hello world (and C++ where the
# target has it) for every target, checks the outputs with the package's
# checkers, and runs them in emu2 (DOS), Wine (Windows), vamos (AmigaOS)
# Hatari with EmuTOS (Atari), os9run (CD-i, with the unicorn Python
# package) and qemu-irix (IRIX) when available.
#
#   sh smoke-test.sh                 test the package this script is in
#   PKG=/path/to/package sh smoke-test.sh
#   HOSTRUN=wine sh smoke-test.sh    test a Windows-hosted package under Wine
#   EMU2=/path/to/emu2 WINE=wine VAMOS=vamos
#   WINE_ARM64=cmd WINE_ARM=cmd      Wine for ARM64 (and ARM64X) and ARM32 programs
#   WINE_ARM64EC=cmd                 Wine built for ARM64EC, for ARM64EC programs
#   EMUTOS_DIR=dir (with hatari on PATH)
#   QEMU_IRIX_DIR=dir (qemu-irix, qemu-irixn32, qemu-irix64, qemu-solaris,
#   qemu-solarisx86)
#   BSDRUN=bsdrun (unix-sdk's, for FreeBSD and NetBSD programs; x86 Linux only)
#   SCORUN=scorun (sco-sdk's, for UnixWare and OpenServer programs; x86 Linux only)
#   AIXRUN=aixrun (aix-sdk's, for 32-bit AIX programs)
#   AIXPS2RUN=aixps2run (aix-sdk's, for AIX PS/2 programs; x86 Linux only)
#                                    runners for the outputs (optional)
#   OUT=dir                          where to build (default: ./smoke-out)
set -u
PKG=${PKG:-$(cd "$(dirname "$0")" && pwd)}
HOSTRUN=${HOSTRUN:-}
EMU2=${EMU2:-$(command -v emu2 || true)}
WINE=${WINE:-$(command -v wine || true)}
VAMOS=${VAMOS:-$(command -v vamos || true)}
DOSBOX=${DOSBOX:-$(command -v dosbox || true)}
OUT=${OUT:-$PWD/smoke-out}
PY=${PYTHON:-python3}
export WINEDEBUG=${WINEDEBUG:--all}
ex=$PKG/examples
tools=$PKG/share/clang-retro
mkdir -p "$OUT"
cp "$ex"/* "$OUT/"
cp "$tools"/amiga-examples/window.c "$tools"/amiga-examples/alibtest.c "$OUT/"
cd "$OUT" || exit 1
if [ -n "$HOSTRUN" ]; then
  CC="$HOSTRUN $PKG/bin/clang.exe" CXX="$HOSTRUN $PKG/bin/clang++.exe"
  READOBJ="$HOSTRUN $PKG/bin/llvm-readobj.exe"
else
  CC="$PKG/bin/clang" CXX="$PKG/bin/clang++"
  READOBJ="$PKG/bin/llvm-readobj"
fi
pass=0 fail=0 skip=0
ok() { pass=$((pass + 1)); echo "PASS $1"; }
bad() { fail=$((fail + 1)); echo "FAIL $1"; [ -f "$2" ] && sed 's/^/    /' "$2" | head -15; }
# build NAME OUTPUT COMPILER ARGS...
build() {
  n=$1 o=$2; shift 2
  if "$@" -o "$o" >"$n.log" 2>&1 && [ -s "$o" ]; then ok "build $n"; return 0; fi
  bad "build $n" "$n.log"; return 1
}
# check NAME EXPECTED COMMAND...: the output must contain EXPECTED (within
# $limit seconds, 60 unless set)
check() {
  n=$1 want=$2; shift 2
  if timeout "${limit:-60}" "$@" >"$n.out" 2>&1 && grep -q "$want" "$n.out"; then ok "$n"; else bad "$n" "$n.out"; fi
}
rundos() {
  if [ -n "$EMU2" ]; then check "run $1" "$2" "$EMU2" "$3" smoke; else skip=$((skip + 1)); fi
}
# runamiga NAME EXPECTED PROGRAM [VAMOS-OPTIONS]
runamiga() {
  if [ -n "$VAMOS" ]; then check "run $1" "$2" "$VAMOS" -q ${4:-} "$3" smoke; else skip=$((skip + 1)); fi
}
# Hatari needs EmuTOS (free, GPL); no Atari ROM is used.
runatari() {
  if command -v hatari >/dev/null && [ -n "${EMUTOS_DIR:-}" ]; then
    check "run $1" "$2" sh "$tools/hatari-run.sh" -m "$4" -w "$2" -T 50 "$3"
  else
    skip=$((skip + 1))
  fi
}
# os9run (cdi-sdk's) runs OS-9 program modules on unicorn; no CD-i ROM is used.
runcdi() {
  if [ -f "$tools/os9run.py" ] && "$PY" -c 'import unicorn' 2>/dev/null; then
    check "run $1" "$2" "$PY" "$tools/os9run.py" $4 "$3" smoke
  else
    skip=$((skip + 1))
  fi
}
# modcheck NAME FILE: an OS-9 module starts with the sync code 0x4AFC
modcheck() {
  if [ "$(od -An -tx1 -N2 "$2" | tr -d ' ')" = 4afc ]; then ok "module $1"; else bad "module $1" /dev/null; fi
}
# prgcheck NAME FILE: a GEMDOS executable starts with 0x601A
prgcheck() {
  if [ "$(od -An -tx1 -N2 "$2" | tr -d ' ')" = 601a ]; then ok "prg $1"; else bad "prg $1" /dev/null; fi
}
# qemu-irix runs IRIX programs with no IRIX system: share/clang-retro/build-qemu-irix.sh.
runirix() {
  if [ -n "${QEMU_IRIX_DIR:-}" ] && [ -x "$QEMU_IRIX_DIR/$3" ]; then
    # qemu-irix, like IRIX, runs only files marked executable, and a
    # Windows-hosted linker (under Wine) writes them without the mode bits.
    chmod +x "$4"
    check "run $1" "$2" "$QEMU_IRIX_DIR/$3" "./$4" smoke
  else
    skip=$((skip + 1))
  fi
}
# runbin NAME EXPECTED FILE [RUNNER...]: run ./FILE with RUNNER. Count a
# skip when RUNNER is empty.
runbin() {
  rn=$1 rwant=$2 rf=$3; shift 3
  if [ -n "${1:-}" ]; then
    # A Windows-hosted linker (under Wine) leaves off the mode bits.
    chmod +x "$rf"
    check "run $rn" "$rwant" "$@" "./$rf" smoke
  else
    skip=$((skip + 1))
  fi
}
# unixcxx PREFIX CFG [RUNNER...]: build hello.cpp as PREFIX-cxx and
# except.cpp as PREFIX-eh with clang++ --config=CFG (libc++, libc++abi
# and libunwind), and run both with RUNNER. If the sysroot has no
# libc++.a yet (its SDK has not shipped libc++), skip both checks.
unixcxx() {
  ux=$1 ucfg=$2; shift 2
  if [ "$($CXX --config=$ucfg -print-file-name=libc++.a)" = libc++.a ]; then
    echo "SKIP $ux-cxx $ux-eh (no libc++ in the sysroot)"
    skip=$((skip + 2))
    return 0
  fi
  build "$ux-cxx" "$ux-cxx" $CXX --config=$ucfg -O2 hello.cpp &&
    runbin "$ux-cxx" "Hello, world from smoke! 42" "$ux-cxx" "$@"
  build "$ux-eh" "$ux-eh" $CXX --config=$ucfg -O2 except.cpp &&
    runbin "$ux-eh" "caught boom, 1 destructor ran" "$ux-eh" "$@"
}
# irixemu NAME: the path of qemu-irix's emulator NAME, or nothing.
irixemu() {
  if [ -n "${QEMU_IRIX_DIR:-}" ] && [ -x "$QEMU_IRIX_DIR/$1" ]; then echo "$QEMU_IRIX_DIR/$1"; fi
}
# DOSBox runs the 32-bit DOS programs (DOS/32A is their stub), and the
# 16-bit programs that need a VGA.
rundos32() {
  if [ -n "$DOSBOX" ]; then
    check "run $1" "$2" env DOSBOX="$DOSBOX" sh "$tools/dosbox-run.sh" "$3" smoke
  else
    skip=$((skip + 1))
  fi
}
runwin() {
  if [ -n "$WINE" ]; then check "run $1" "$2" "$WINE" "$3" smoke; else skip=$((skip + 1)); fi
}

echo "== 16-bit DOS (i8086-msdos)"
for m in tiny small medium compact large huge huge16; do
  case $m in tiny) e=com ;; *) e=exe ;; esac
  case $m in huge16) mf="-mcmodel=huge -msize-t=16" ;; *) mf="-mcmodel=$m" ;; esac
  build "dos-$m" "dos-$m.$e" $CC --config=dos.cfg $mf -Os hello.c &&
    rundos "dos-$m" "Hello, world from smoke! 42 123456789 3.25" "dos-$m.$e"
done
# PDCurses writes to video memory, which emu2 keeps only with a terminal:
# run it under script(1), where its output has cursor movement in it.
for m in small large; do
  build "dos-$m-curses" "dos-$m-curses.exe" $CC --config=dos.cfg -mcmodel=$m -Os curses.c -lcurses || continue
  if [ -n "$EMU2" ] && command -v script >/dev/null; then
    check "run dos-$m-curses" "curses:.*ok" \
      sh -c "script -qec '$EMU2 dos-$m-curses.exe' /dev/null </dev/null"
  else
    skip=$((skip + 1))
  fi
done
# The DOS headers of the old compilers. dosapi reads the keyboard through
# the BIOS, so emu2 needs a terminal (script(1)); msgraph draws in VGA
# modes and reads the pixels back, so it runs in DOSBox. dosext and libext
# test the DOS calls and the library extensions.
for m in tiny small large huge; do
  case $m in tiny) e=com ;; *) e=exe ;; esac
  build "dos-$m-dosapi" "dos-$m-dosapi.$e" $CC --config=dos.cfg -mcmodel=$m -Os \
    "$tools/dos-tests/dosapi.c" || continue
  if [ -n "$EMU2" ] && command -v script >/dev/null; then
    check "run dos-$m-dosapi" "ALL PASSED" \
      sh -c "script -qec '$EMU2 dos-$m-dosapi.$e' /dev/null </dev/null"
  else
    skip=$((skip + 1))
  fi
  # The package has msgraph.c when it was assembled with CONSOLEUI.
  if [ -f "$tools/dos-tests/msgraph.c" ]; then
    build "dos-$m-msgraph" "dos-$m-msgraph.$e" $CC --config=dos.cfg -mcmodel=$m -Os \
      "$tools/dos-tests/msgraph.c" -lgraph &&
      rundos32 "dos-$m-msgraph" "ALL PASSED" "dos-$m-msgraph.$e"
  fi
  # <xms.h> and <ems.h>: DOSBox has an XMS driver and an EMS manager.
  build "dos-$m-memext" "dos-$m-memext.$e" $CC --config=dos.cfg -mcmodel=$m -Os \
    "$tools/dos-tests/memext.c" &&
    rundos32 "dos-$m-memext" "PASS memext" "dos-$m-memext.$e"
  # The DOS calls (dosext) and the library extensions (libext): in emu2,
  # and dosext also in DOSBox, which has more of the DOS calls.
  for t in dosext libext; do
    build "dos-$m-$t" "dos-$m-$t.$e" $CC --config=dos.cfg -mcmodel=$m -Os \
      "$tools/dos-tests/$t.c" || continue
    if [ -n "$EMU2" ] && command -v script >/dev/null; then
      check "run dos-$m-$t" "ALL PASSED" \
        sh -c "script -qec '$EMU2 dos-$m-$t.$e' /dev/null </dev/null"
    else
      skip=$((skip + 1))
    fi
  done
  [ -f "dos-$m-dosext.$e" ] && rundos32 "dos-$m-dosext-dosbox" "ALL PASSED" "dos-$m-dosext.$e"
  # Descriptors that are not DOS handles (<sys/fdops.h>), and the socket
  # library on the loopback interface (only the models that have it).
  build "dos-$m-fdops" "dos-$m-fdops.$e" $CC --config=dos.cfg $mf -Os "$tools/dos-tests/fdops.c" &&
    rundos "dos-$m-fdops" "ALL PASSED" "dos-$m-fdops.$e"
  case $m in
    large | huge | huge16)
      build "dos-$m-net" "dos-$m-net.exe" $CC --config=dos.cfg $mf -Os \
        "$tools/dos-tests/loopback.c" -lsocket &&
        rundos "dos-$m-net" "ALL PASSED" "dos-$m-net.exe"
      build "dos-$m-watt" "dos-$m-watt.exe" $CC --config=dos.cfg $mf -Os \
        "$tools/dos-tests/watt.c" -lsocket &&
        rundos "dos-$m-watt" "ALL PASSED" "dos-$m-watt.exe"
      ;;
  esac
done
build "dos-small-cxx" dos-small-cxx.exe $CXX --config=dos.cfg -mcmodel=small -Os hello.cpp &&
  rundos "dos-small-cxx" "Hello, world from smoke! 42" dos-small-cxx.exe
# std::atomic on an 8086: calls to compiler-rt that turn interrupts off.
for m in small large; do
  build "dos-$m-atomic" "dos-$m-atomic.exe" $CXX --config=dos.cfg -mcmodel=$m -Os atomic.cpp &&
    rundos "dos-$m-atomic" "atomics ok 42 123456789" "dos-$m-atomic.exe"
done
# Turbo Vision waits for the keyboard, so it is only built.
for m in medium large huge huge16; do
  case $m in huge16) mf="-mcmodel=huge -msize-t=16" ;; *) mf="-mcmodel=$m" ;; esac
  build "dos-$m-tvision" "dos-$m-tvision.exe" $CXX --config=dos.cfg $mf -Os tvhello.cpp -ltvision
done
build "dos-large-eh" dos-large-eh.exe $CXX --config=dos.cfg -mcmodel=large -Os -fexceptions -frtti except.cpp &&
  rundos "dos-large-eh" "caught boom, 1 destructor ran" dos-large-eh.exe

echo "== 32-bit DOS (i386-pc-msdos)"
build "dos32" dos32.exe $CC --config=dos32.cfg -Os hello.c &&
  rundos32 "dos32" "Hello, world from smoke! 42 123456789 3.25" dos32.exe
build "dos32-cxx" dos32-cxx.exe $CXX --config=dos32.cfg -Os hello.cpp &&
  rundos32 "dos32-cxx" "Hello, world from smoke! 42" dos32-cxx.exe
# (build sets n, so the loop uses tn.)
for t in libc:c hw:c cxx:cpp threads:cpp; do
  tn=${t%%:*} e=${t#*:}
  case $e in c) cc=$CC ;; *) cc=$CXX ;; esac
  build "dos32-$tn" "dos32-$tn.exe" $cc --config=dos32.cfg -O2 "$tools/dos32-tests/$tn.$e" &&
    rundos32 "dos32-$tn" "PASS dos32 $tn" "dos32-$tn.exe"
done
build "dos32-fdops" dos32-fdops.exe $CC --config=dos32.cfg -O2 "$tools/dos-tests/fdops.c" &&
  rundos32 "dos32-fdops" "ALL PASSED" dos32-fdops.exe
build "dos32-net" dos32-net.exe $CC --config=dos32.cfg -O2 "$tools/dos-tests/loopback.c" -lsocket &&
  rundos32 "dos32-net" "ALL PASSED" dos32-net.exe
build "dos32-watt" dos32-watt.exe $CC --config=dos32.cfg -O2 "$tools/dos-tests/watt.c" -lsocket &&
  rundos32 "dos32-watt" "ALL PASSED" dos32-watt.exe
# <xms.h> and <ems.h>. DOS/32A takes all extended memory unless the
# program has a limit, which dos32a-extmem.py sets.
build "dos32-memext" dos32-memext.exe $CC --config=dos32.cfg -O2 "$tools/dos-tests/memext.c" &&
  check "dos32a-extmem" "4096 KiB" $PY "$tools/dos32a-extmem.py" dos32-memext.exe 4096 &&
  rundos32 "dos32-memext" "PASS memext" dos32-memext.exe

echo "== 16-bit Windows (i8086-win16)"
for v in win16 win31 win30 win2 win1; do
  build "$v" "$v.exe" $CC --config=$v.cfg -Os hello.c || continue
  case $v in
  win30) chk="--real-mode --version 3.00" ;;
  win2) chk="--real-mode --version 2.03" ;;
  win1) chk="--real-mode --version 1.01" ;;
  win31) chk="--protmode --version 3.10" ;;
  *) chk="--protmode" ;;
  esac
  check "ne-check $v" "" $PY "$tools/ne-check.py" $chk "$v.exe"
  runwin "$v" "Hello, world from smoke! 42 123456789 3.25" "$v.exe"
done
build "win16-large-cxx" win16-large-cxx.exe $CXX --config=win16.cfg -mcmodel=large -Os hello.cpp &&
  runwin "win16-large-cxx" "Hello, world from smoke! 42" win16-large-cxx.exe
build "win16-large-atomic" win16-large-atomic.exe $CXX --config=win16.cfg -mcmodel=large -Os atomic.cpp &&
  runwin "win16-large-atomic" "atomics ok 42 123456789" win16-large-atomic.exe

echo "== 32-bit Windows"
for v in win32s nt31 nt35 nt351 nt4 win95 win95-crtdll win98 winme win2000 winxp; do
  build "$v" "$v.exe" $CC --config=$v.cfg -O2 hello.c || continue
  case $v in
  win32s | nt31) chk="--nt 3.10" ;;
  nt35) chk="--nt 3.50" ;;
  nt351) chk="--nt 3.51" ;;
  win2000) chk="--nt 5.0" ;;
  winxp) chk="--nt 5.1" ;;
  *) chk="" ;;
  esac
  check "check-imports $v" "" $PY "$tools/check-imports.py" $chk "$v.exe"
  runwin "$v" "Hello, world from smoke! 42 123456789 3.25" "$v.exe"
done
# C++ (libc++) on every 32-bit Windows before Vista.
for v in win32s nt31 nt35 nt351 nt4 win95 win95-crtdll win98 winme win2000 winxp; do
  case $v in
  win32s | nt31) chk="--nt 3.10" ;;
  nt35) chk="--nt 3.50" ;;
  nt351) chk="--nt 3.51" ;;
  win2000) chk="--nt 5.0" ;;
  winxp) chk="--nt 5.1" ;;
  *) chk="" ;;
  esac
  build "$v-cxx" "$v-cxx.exe" $CXX --config=$v.cfg -O2 hello.cpp &&
    { check "check-imports $v-cxx" "" $PY "$tools/check-imports.py" $chk "$v-cxx.exe"; runwin "$v-cxx" "Hello, world from smoke! 42" "$v-cxx.exe"; }
  build "$v-eh" "$v-eh.exe" $CXX --config=$v.cfg -O2 except.cpp &&
    { check "check-imports $v-eh" "" $PY "$tools/check-imports.py" $chk "$v-eh.exe"; runwin "$v-eh" "caught boom, 1 destructor ran" "$v-eh.exe"; }
  build "$v-threads" "$v-threads.exe" $CXX --config=$v.cfg -O2 threads.cpp &&
    { check "check-imports $v-threads" "" $PY "$tools/check-imports.py" $chk "$v-threads.exe"; runwin "$v-threads" "threads total 10000 OK" "$v-threads.exe"; }
done

# Windows XP x64 and Server 2003 x64 (winxp-x64.cfg), C and C++ (libc++):
# the imports must be in NT 5.2.
if [ -f "$PKG/bin/winxp-x64.cfg" ] && [ -d "$PKG/sysroots/winxp-x64" ]; then
  echo "== Windows XP x64 and Server 2003 x64"
  v=winxp-x64
  build "$v" "$v.exe" $CC --config=$v.cfg -O2 hello.c &&
    { check "check-imports $v" "" $PY "$tools/check-imports.py" --nt 5.2 "$v.exe"; runwin "$v" "Hello, world from smoke! 42 123456789 3.25" "$v.exe"; }
  for p in hello.cpp:"Hello, world from smoke! 42" \
      except.cpp:"caught boom, 1 destructor ran" \
      threads.cpp:"threads total 10000 OK"; do
    src=${p%%:*} want=${p#*:} t=$v-${src%.cpp}
    build "$t" "$t.exe" $CXX --config=$v.cfg -O2 "$src" || continue
    check "check-imports $t" "" $PY "$tools/check-imports.py" --nt 5.2 "$t.exe"
    runwin "$t" "$want" "$t.exe"
  done
fi

# The same with libstdc++ (GCC's C++ library), on every 32 and 64-bit
# Windows, when the package's sysroots have it.
if ls "$PKG"/sysroots/win2k-xp/lib/gcc/mingw32/*/libstdc++.a >/dev/null 2>&1; then
  for v in win32s nt31 nt35 nt351 nt4 win95 win95-crtdll win98 winme win2000 winxp \
      vista win7 win10 win10-x64 winxp-x64; do
    [ -f "$PKG/bin/$v.cfg" ] || continue
    case $v in
    win32s | nt31) chk="--nt 3.10" ;;
    nt35) chk="--nt 3.50" ;;
    nt351) chk="--nt 3.51" ;;
    win2000) chk="--nt 5.0" ;;
    winxp) chk="--nt 5.1" ;;
    winxp-x64) chk="--nt 5.2" ;;
    *) chk="" ;;
    esac
    for p in hello.cpp:"Hello, world from smoke! 42" \
        except.cpp:"caught boom, 1 destructor ran" \
        threads.cpp:"threads total 10000 OK"; do
      src=${p%%:*} want=${p#*:} t=$v-gnu-${src%.cpp}
      build "$t" "$t.exe" $CXX --config=$v.cfg -stdlib=libstdc++ -O2 "$src" || continue
      # check-imports.py is for Windows before Vista.
      case $v in
      vista | win7 | win10 | win10-x64) ;;
      *) check "check-imports $t" "" $PY "$tools/check-imports.py" $chk "$t.exe" ;;
      esac
      runwin "$t" "$want" "$t.exe"
    done
  done
else
  # Sysroots built without GCC_SRC have no libstdc++.
  echo "SKIP libstdc++ (not in the Windows sysroots)"
  skip=$((skip + 1))
fi

echo "== Type libraries (midl and widl)"
if [ -n "$HOSTRUN" ]; then MIDL="$HOSTRUN $PKG/bin/midl.exe"; else MIDL="$PKG/bin/midl"; fi
if [ -x "$PKG/bin/midl" ] || [ -f "$PKG/bin/midl.exe" ]; then
  # An MFC-style ODL file, compiled as MKTYPLIB would, then used from C.
  if $MIDL /nologo /mktyplib203 /win32 /tlb smoke.tlb /h smoke.h /iid smoke_i.c smoke.odl >midl.log 2>&1 &&
    [ -s smoke.tlb ] && [ -s smoke.h ]; then
    ok "midl smoke.odl"
    build "typelib" typelib.exe $CC --config=winxp.cfg -O2 typelib.c smoke_i.c -loleaut32 -luuid &&
      runwin "typelib" "typelib SmokeLib: 2 types, ISmoke 2 functions 2 properties" typelib.exe
    # The headers #import makes of it, used from C++ with the COM support
    # library.
    if [ -n "$HOSTRUN" ]; then TLBIMPORT="$HOSTRUN $PKG/bin/tlbimport.exe"; else TLBIMPORT="$PKG/bin/tlbimport"; fi
    if $TLBIMPORT -o . -L "$PKG/sysroots/win2k-xp/lib" smoke.tlb >tlbimport.log 2>&1 &&
      [ -s smoke.tlh ] && [ -s smoke.tli ]; then
      ok "tlbimport smoke.tlb"
      build "import" import.exe $CXX --config=winxp.cfg -O2 -fms-extensions import.cpp -x c smoke_i.c &&
        runwin "import" "import SmokeLib::ISmoke ok" import.exe
    else
      bad "tlbimport smoke.tlb" tlbimport.log
    fi
  else
    bad "midl smoke.odl" midl.log
  fi
else
  bad "midl is in the package" /dev/null
fi

echo "== 32-bit Windows with picolibc (no C runtime DLL)"
# nocrt NAME FILE: the program imports no C runtime DLL
nocrt() {
  if grep -qiE 'msvcrt|crtdll|ucrtbase' "$2"; then bad "no C runtime DLL $1" /dev/null; else ok "no C runtime DLL $1"; fi
}
for v in win32-picolibc nt31-picolibc; do
  chk=; [ $v = nt31-picolibc ] && chk="--nt 3.10"
  for p in hello.c:"Hello, world from smoke! 42 123456789 3.25" \
      hello.cpp:"Hello, world from smoke! 42" \
      except.cpp:"caught boom, 1 destructor ran" \
      threads.cpp:"threads total 10000 OK"; do
    src=${p%%:*} want=${p#*:} t=$v-${src%.*}-${src##*.}
    case $src in *.cpp) cc=$CXX ;; *) cc=$CC ;; esac
    build "$t" "$t.exe" $cc --config=$v.cfg -O2 "$src" || continue
    nocrt "$t" "$t.exe"
    check "check-imports $t" "" $PY "$tools/check-imports.py" $chk "$t.exe"
    runwin "$t" "$want" "$t.exe"
  done
done

# A DLL that LoadLibrary loads gets native TLS only on Vista and later;
# win32-picolibc-emutls.cfg builds one with emulated TLS and no TLS
# directory. The program that loads it uses native TLS.
if [ -f "$PKG/bin/win32-picolibc-emutls.cfg" ]; then
  if build win32-picolibc-tlsdll tlsdll.dll $CXX --config=win32-picolibc-emutls.cfg -O2 -shared tlsdll.cpp; then
    nocrt win32-picolibc-tlsdll tlsdll.dll
    if $READOBJ --coff-tls-directory tlsdll.dll | grep -q AddressOfCallBacks; then
      bad "no TLS directory win32-picolibc-tlsdll" /dev/null
    else
      ok "no TLS directory win32-picolibc-tlsdll"
    fi
    build win32-picolibc-tlsload tlsload.exe $CXX --config=win32-picolibc.cfg -O2 tlsload.cpp &&
      runwin win32-picolibc-tlsload "tls dll ok" tlsload.exe
  fi
fi

echo "== Windows Vista, 7, 8, 8.1, 10 (32 and 64-bit)"
for v in vista win7 win8 win81 win10 vista-x64 win7-x64 win8-x64 win81-x64 win10-x64; do
  build "$v" "$v.exe" $CC --config=$v.cfg -O2 hello.c &&
    runwin "$v" "Hello, world from smoke! 42 123456789 3.25" "$v.exe"
  build "$v-cxx" "$v-cxx.exe" $CXX --config=$v.cfg -O2 hello.cpp &&
    runwin "$v-cxx" "Hello, world from smoke! 42" "$v-cxx.exe"
done
for v in win7 win10-x64; do
  build "$v-eh" "$v-eh.exe" $CXX --config=$v.cfg -O2 except.cpp &&
    runwin "$v-eh" "caught boom, 1 destructor ran" "$v-eh.exe"
  build "$v-threads" "$v-threads.exe" $CXX --config=$v.cfg -O2 threads.cpp &&
    runwin "$v-threads" "threads total 10000 OK" "$v-threads.exe"
done

echo "== Windows on ARM (ARM64, ARM64EC, ARM64X and ARMv7)"
# pemachine NAME FILE MACHINE: the PE file is for MACHINE (llvm-readobj's
# name, such as IMAGE_FILE_MACHINE_ARM64)
pemachine() {
  if $READOBJ --file-headers "$2" | grep -q "Machine: $3 "; then
    ok "machine $1"; else bad "machine $1" /dev/null; fi
}
# Wine for ARM64 or ARM32 Linux runs these programs (WINE_ARM64, WINE_ARM:
# for example a script that runs wine in an ARM chroot with qemu-user).
runwinarm() {
  if [ -n "$1" ]; then check "run $2" "$3" $1 "$4" smoke; else skip=$((skip + 1)); fi
}
if [ -d "$PKG/sysroots/win-arm64" ]; then
  # ARM64X files run as ARM64 in an ARM64 process. Wine for ARM64 runs
  # ARM64EC code only when it is built for ARM64EC, thus WINE_ARM64EC.
  for v in win10-arm64:ARM64 win11-arm64ec:ARM64EC win11-arm64x:ARM64X \
      win8-arm:ARMNT win81-arm:ARMNT win10-arm:ARMNT; do
    m=${v#*:} v=${v%%:*}
    [ -f "$PKG/bin/$v.cfg" ] || continue
    case $m in
    ARM64|ARM64X) w=${WINE_ARM64:-} ;;
    ARM64EC) w=${WINE_ARM64EC:-} ;;
    *) w=${WINE_ARM:-} ;;
    esac
    for p in hello.c:"Hello, world from smoke! 42 123456789 3.25" \
        hello.cpp:"Hello, world from smoke! 42" \
        except.cpp:"caught boom, 1 destructor ran" \
        threads.cpp:"threads total 10000 OK"; do
      src=${p%%:*} want=${p#*:} t=$v-${src%.*}-${src##*.}
      case $src in *.cpp) cc=$CXX ;; *) cc=$CC ;; esac
      build "$t" "$t.exe" $cc --config=$v.cfg -O2 "$src" || continue
      pemachine "$t" "$t.exe" IMAGE_FILE_MACHINE_$m
      runwinarm "$w" "$t" "$want" "$t.exe"
    done
  done
else
  echo "SKIP Windows on ARM (no win-arm64 sysroot)"
  skip=$((skip + 1))
fi

# Build the C++ tests (libc++, exceptions, std::thread) for the Windows NT
# RISC config CFG ($1), when its sysroot ($2) has libc++, and check the
# machine ($3) and the imports. No emulator runs these programs in CI.
ntrisc_cxx() {
  [ -f "$PKG/sysroots/$2/lib/libc++.a" ] || return 0
  for src in hello.cpp except.cpp threads.cpp; do
    t=$1-${src%.*}
    build "$t" "$t.exe" $CXX --config="$1.cfg" -O2 "$src" || continue
    pemachine "$t" "$t.exe" "$3"
    check "check-imports $t" "" $PY "$tools/check-imports.py" --nt 4.0 "$t.exe"
  done
}

echo "== Windows NT on MIPS (win-mips)"
# There is no MIPS Wine: the test builds the program, checks the machine
# and checks the imports for Windows NT 4.0.
if [ -d "$PKG/sysroots/win-mips" ] && [ -f "$PKG/bin/nt4-mips.cfg" ]; then
  if build nt4-mips nt4-mips.exe $CC --config=nt4-mips.cfg -O2 hello.c; then
    pemachine nt4-mips nt4-mips.exe IMAGE_FILE_MACHINE_R4000
    check "check-imports nt4-mips" "" $PY "$tools/check-imports.py" --nt 4.0 \
      nt4-mips.exe
  fi
  ntrisc_cxx nt4-mips win-mips IMAGE_FILE_MACHINE_R4000
else
  echo "SKIP Windows NT on MIPS (no win-mips sysroot)"
  skip=$((skip + 1))
fi

# Windows NT 4.0 on PowerPC: build only (no emulator runs these programs).
if [ -d "$PKG/sysroots/win-ppc" ] && [ -f "$PKG/bin/nt4-ppc.cfg" ]; then
  echo "== Windows NT 4.0 on PowerPC (win-ppc)"
  if build nt4-ppc nt4-ppc.exe $CC --config=nt4-ppc.cfg -O2 hello.c; then
    pemachine nt4-ppc nt4-ppc.exe IMAGE_FILE_MACHINE_POWERPC
    check "check-imports nt4-ppc" "" $PY "$tools/check-imports.py" --nt 4.0 nt4-ppc.exe
  fi
  ntrisc_cxx nt4-ppc win-ppc IMAGE_FILE_MACHINE_POWERPC
else
  echo "SKIP Windows NT on PowerPC (no win-ppc sysroot)"
  skip=$((skip + 1))
fi

# Windows NT on the Alpha: build only. The es40 emulator needs Windows media
# that the CI cannot have (win32-sdk's tools/es40-test.py runs the tests
# locally).
if [ -d "$PKG/sysroots/win-alpha" ] && [ -f "$PKG/bin/nt4-alpha.cfg" ]; then
  echo "== Windows NT on the Alpha (win-alpha)"
  if build nt4-alpha nt4-alpha.exe $CC --config=nt4-alpha.cfg -O2 hello.c; then
    pemachine nt4-alpha nt4-alpha.exe IMAGE_FILE_MACHINE_ALPHA
    check "check-imports nt4-alpha" "" $PY "$tools/check-imports.py" --nt 4.0 \
      nt4-alpha.exe
  fi
  ntrisc_cxx nt4-alpha win-alpha IMAGE_FILE_MACHINE_ALPHA
else
  echo "SKIP Windows NT on the Alpha (no win-alpha sysroot)"
  skip=$((skip + 1))
fi

echo "== AmigaOS (m68k-amigaos)"
for cpu in 68000 68020 68040; do
  build "amiga-$cpu" "amiga-$cpu" $CC --config=amiga.cfg -mcpu=$cpu -O2 hello.c &&
    runamiga "amiga-$cpu" "Hello, world from smoke! 42 123456789 3.25" "amiga-$cpu"
done

# OS calls through the AmigaOS headers and libamiga.a.
build "amiga-window" "amiga-window" $CC --config=amiga.cfg -O2 window.c
build "amiga-alibtest" "amiga-alibtest" $CC --config=amiga.cfg -O2 alibtest.c

# C++26 with libc++: ranges, std::format, coroutines, exceptions and RTTI.
# The program is larger than vamos's default memory.
build "amiga-cxx26" amiga-cxx26 $CXX --config=amiga.cfg -std=c++26 -Os \
  "$tools/amiga-examples/cxx26.cpp" &&
  runamiga "amiga-cxx26" "PASS" amiga-cxx26 "-m 4096"

echo "== Atari TOS (m68k-atari-tos)"
for t in 68000:st 68030:falcon; do
  cpu=${t%%:*} m=${t#*:}
  build "atari-$cpu" "atari-$cpu.tos" $CC --config=atari.cfg -mcpu=$cpu -O2 hello.c &&
    prgcheck "atari-$cpu" "atari-$cpu.tos" &&
    runatari "atari-$cpu" "Hello, world from .! 42 123456789 3.25" "atari-$cpu.tos" "$m"
done
build "atari-gem" atari-gem.prg $CC --config=atari.cfg -O2 "$tools/atari-examples/gemhello.c" -lgem &&
  prgcheck "atari-gem" atari-gem.prg
build "atari-cxx26" atari-cxx26.tos $CXX --config=atari.cfg -std=c++26 -Os \
  "$tools/atari-examples/cxx26.cpp" &&
  prgcheck "atari-cxx26" atari-cxx26.tos &&
  runatari "atari-cxx26" "PASS" atari-cxx26.tos st

if [ -d "$PKG/m68k-cdi" ]; then
  echo "== Philips CD-i (m68k-cdi)"
  for cpu in 68000 68020; do
    build "cdi-$cpu" "cdi-$cpu" $CC --config=cdi.cfg -mcpu=$cpu -O2 hello.c &&
      modcheck "cdi-$cpu" "cdi-$cpu" &&
      runcdi "cdi-$cpu" "Hello, world from smoke! 42 123456789 3.25" "cdi-$cpu" "--cpu $cpu"
  done
  build "cdi-sysinfo" cdi-sysinfo $CC --config=cdi.cfg -O2 "$tools/cdi-examples/sysinfo.c" &&
    modcheck "cdi-sysinfo" cdi-sysinfo
fi

if [ -d "$PKG/mips-sgi-irix" ]; then
  echo "== SGI IRIX (mips-sgi-irix, mips64-sgi-irix)"
  for a in o32:irix.cfg:qemu-irix n32:irixn32.cfg:qemu-irixn32 64:irix64.cfg:qemu-irix64; do
    abi=${a%%:*} rest=${a#*:}; cfg=${rest%%:*} emu=${rest#*:}
    build "irix-$abi" "irix-$abi" $CC --config=$cfg -O2 hello.c &&
      runirix "irix-$abi" "Hello, world from smoke! 42 123456789 3.25" "$emu" "irix-$abi"
    unixcxx "irix-$abi" "$cfg" $(irixemu "$emu")
  done
fi

if [ -d "$PKG/sparc-sun-solaris" ]; then
  echo "== Solaris (sparc-sun-solaris)"
  # qemu-solaris, built with qemu-irix, runs SPARC V8 programs; V8+ ones
  # (for UltraSPARC) are only built.
  build "solaris-v8" "solaris-v8" $CC --config=solaris.cfg -O2 hello.c &&
    runirix "solaris-v8" "Hello, world from smoke! 42 123456789 3.25" qemu-solaris "solaris-v8"
  build "solaris-v8plus" "solaris-v8plus" $CC --config=solaris.cfg -mcpu=v9 -O2 hello.c
  unixcxx solaris-v8 solaris.cfg $(irixemu qemu-solaris)
fi

if [ -d "$PKG/i386-pc-solaris" ]; then
  echo "== Solaris (i386-pc-solaris)"
  # qemu-solarisx86, built with qemu-irix, runs them.
  build "solaris-x86" "solaris-x86" $CC --config=solarisx86.cfg -O2 hello.c &&
    runirix "solaris-x86" "Hello, world from smoke! 42 123456789 3.25" qemu-solarisx86 "solaris-x86"
  build "solaris-p4" "solaris-p4" $CC --config=solarisx86.cfg -march=pentium4 -O2 hello.c &&
    runirix "solaris-p4" "Hello, world from smoke! 42 123456789 3.25" qemu-solarisx86 "solaris-p4"
  unixcxx solaris-x86 solarisx86.cfg $(irixemu qemu-solarisx86)
fi

for b in freebsd:FreeBSD netbsd:NetBSD; do
  os=${b%%:*}
  [ -d "$PKG/i386-unknown-$os" ] || continue
  echo "== ${b#*:} (i386-unknown-$os)"
  # bsdrun runs static i386 FreeBSD and NetBSD programs on Linux.
  for c in i486: p4:-march=pentium4; do
    n=$os-${c%%:*}
    build "$n" "$n" $CC --config=$os.cfg ${c#*:} -O2 hello.c &&
      if [ -n "${BSDRUN:-}" ]; then
        # A Windows-hosted linker (under Wine) leaves off the mode bits.
        chmod +x "$n"
        check "run $n" "Hello, world from smoke! 42 123456789 3.25" "$BSDRUN" "./$n" smoke
      else
        skip=$((skip + 1))
      fi
  done
  unixcxx "$os" "$os.cfg" ${BSDRUN:-}
done

if [ -d "$PKG/i386-pc-sco" ]; then
  echo "== SCO UnixWare and OpenServer (i386-pc-sco)"
  # scorun runs static i386 SCO programs on Linux.
  for c in i386: i486:-march=i486; do
    n=sco-${c%%:*}
    build "$n" "$n" $CC --config=sco.cfg ${c#*:} -O2 hello.c &&
      if [ -n "${SCORUN:-}" ]; then
        # A Windows-hosted linker (under Wine) leaves off the mode bits.
        chmod +x "$n"
        check "run $n" "Hello, world from smoke! 42 123456789 3.25" "$SCORUN" "./$n" smoke
      else
        skip=$((skip + 1))
      fi
  done
  unixcxx sco sco.cfg ${SCORUN:-}
fi

if [ -d "$PKG/powerpc-ibm-aix" ]; then
  echo "== AIX (powerpc-ibm-aix)"
  # aixrun interprets static 32-bit AIX programs and emulates their /unix
  # kernel calls.
  for c in 601: 604:-mcpu=604; do
    n=aix-${c%%:*}
    build "$n" "$n" $CC --config=aix.cfg ${c#*:} -O2 hello.c &&
      if [ -n "${AIXRUN:-}" ]; then
        check "run $n" "Hello, world from smoke! 42 123456789 3.25" "$AIXRUN" "./$n" smoke
      else
        skip=$((skip + 1))
      fi
  done
  unixcxx aix aix.cfg ${AIXRUN:-}
fi

if [ -d "$PKG/i386-ibm-aixps2" ]; then
  echo "== AIX PS/2 (i386-ibm-aixps2)"
  # aixps2run runs static AIX PS/2 (i386 COFF) programs on Linux.
  for c in i386: i486:-march=i486; do
    n=aixps2-${c%%:*}
    build "$n" "$n" $CC --config=aixps2.cfg ${c#*:} -O2 hello.c &&
      if [ -n "${AIXPS2RUN:-}" ]; then
        chmod +x "$n"
        check "run $n" "Hello, world from smoke! 42 123456789 3.25" "$AIXPS2RUN" "./$n" smoke
      else
        skip=$((skip + 1))
      fi
  done
  unixcxx aixps2 aixps2.cfg ${AIXPS2RUN:-}
fi

# macOS 11 and later (macos11*.cfg, sysroots/macos11): C, C++ and
# Objective-C for arm64, x86_64 and both (universal). No emulator here
# runs macOS programs, thus the test only examines the Mach-O files.
if [ -d "$PKG/sysroots/macos11" ] && [ -f "$PKG/bin/macos11.cfg" ]; then
  echo "== macOS 11 and later (sysroots/macos11)"
  if [ -n "$HOSTRUN" ]; then
    LIPO="$HOSTRUN $PKG/bin/llvm-lipo.exe" OBJDUMP="$HOSTRUN $PKG/bin/llvm-objdump.exe"
  else
    LIPO="$PKG/bin/llvm-lipo" OBJDUMP="$PKG/bin/llvm-objdump"
  fi
  for v in macos11-arm64:arm64 macos11-x86_64:x86_64 "macos11:x86_64 arm64"; do
    archs=${v#*:} v=${v%%:*}
    for src in hello.c hello.cpp except.cpp threads.cpp macos.m; do
      t=$v-${src%.*}-${src##*.}
      case $src in
      *.cpp) set -- $CXX -std=c++17 ;;
      *.m) set -- $CC -fobjc-arc -framework Foundation ;;
      *) set -- $CC ;;
      esac
      build "$t" "$t" "$@" --config=$v.cfg -O2 "$src" || continue
      # The processors of the file (both, in a universal file), and the
      # ad hoc signature that macOS requires on arm64.
      # llvm-lipo puts a space after the last name; echo removes it.
      # shellcheck disable=SC2046 # the word splitting is intended
      if [ "$(echo $($LIPO -archs "$t" 2>&1 | tr -d '\r'))" = "$archs" ]; then
        ok "archs $t"; else bad "archs $t" /dev/null; fi
      case $archs in
      *arm64*)
        if $OBJDUMP --macho --arch=arm64 --private-headers "$t" | grep -q LC_CODE_SIGNATURE; then
          ok "signature $t"; else bad "signature $t" /dev/null; fi
        ;;
      esac
    done
  done
else
  echo "SKIP macOS 11 (no sysroots/macos11)"
  skip=$((skip + 1))
fi

echo "== Windows kernel-mode drivers and VxDs"
# The test driver with every *-ddk.cfg, checked and (in a 32-bit and the
# default 64-bit Wine prefix) loaded; the test VxD, checked (no emulator
# here runs VxDs).
if [ -z "$HOSTRUN" ] && [ -f "$tools/ddk/run-tests.sh" ]; then
  limit=900; check "ddk drivers" "ddk tests: [0-9]* passed, 0 failed" \
    env CFGDIR="$PKG/bin" WORK="$OUT/ddk" WINE="$WINE" PYTHON="$PY" sh "$tools/ddk/run-tests.sh"
  limit=
else
  skip=$((skip + 1))
fi
if [ -z "$HOSTRUN" ] && [ -f "$tools/vxd/run-tests.sh" ]; then
  limit=300; check "vxd" "vxd tests: [1-9][0-9]* passed, 0 failed" \
    env CFGDIR="$PKG/bin" WORK="$OUT/vxd" PYTHON="$PY" sh "$tools/vxd/run-tests.sh"
  limit=
else
  skip=$((skip + 1))
fi

echo "== Microsoft SDKs and DDKs (import-ms-sdk.py with fake kits)"
if [ -z "$HOSTRUN" ] && [ -f "$tools/ms-sdk/run-test.sh" ]; then
  check "ms-sdk import" "ms-sdk import test passed" \
    env BIN="$PKG/bin" WORK="$OUT/ms-sdk" PYTHON="$PY" sh "$tools/ms-sdk/run-test.sh"
else
  skip=$((skip + 1))
fi

echo "== $pass passed, $fail failed, $skip runs skipped (no emu2, DOSBox, Wine, vamos, Hatari, unicorn or qemu-irix)"
[ "$fail" = 0 ]
