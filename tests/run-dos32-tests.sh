#!/bin/sh
# Builds the 32-bit DOS tests (tests/dos32) at each optimization level and
# runs them in DOSBox (packaging/dosbox-run.sh). Reports which fail.
#
#   BIN      directory with clang and omf-ld
#   SYSROOT  the i386-msdos sysroot (default: BIN/../i386-msdos)
#   DOSBOX   DOSBox (default: dosbox on PATH)
#   OPTS     optimization levels (default: O0 Os O2)
#   NO_CXX   set to skip the C++ tests
: "${BIN:?set BIN}"
tests=$(cd "$(dirname "$0")" && pwd)
run=$tests/../packaging/dosbox-run.sh
out=${WORK:-$PWD/build-dos32-tests}
mkdir -p "$out"
cd "$out" || exit 1
sys=${SYSROOT:+--sysroot=$SYSROOT}
pass=0 fail=0
# check NAME PATTERN COMMAND...: the command must succeed, and its output
# must have PATTERN (when it is not empty).
check() {
  name=$1 pattern=$2
  shift 2
  if "$@" >"$name.out" 2>&1 && { [ -z "$pattern" ] || grep -q -- "$pattern" "$name.out"; }; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1))
    echo "FAIL $name"
    sed 's/^/    /' "$name.out" | head -20
  fi
}
for o in ${OPTS:-O0 Os O2}; do
  check "build libc-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/dos32/libc.c" -o "libc$o.exe"
  check "run libc-$o" "PASS dos32 libc" sh "$run" "libc$o.exe" hello
  check "build hw-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/dos32/hw.c" -o "hw$o.exe"
  check "run hw-$o" "PASS dos32 hw" sh "$run" "hw$o.exe"
  check "build fdops-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/libc/fdops.c" -o "fdops$o.exe"
  check "run fdops-$o" "ALL PASSED" sh "$run" "fdops$o.exe"
  check "build posix-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/libc/posix.c" -o "posix$o.exe"
  check "run posix-$o" "ALL PASSED" sh "$run" "posix$o.exe"
  check "build signals-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/libc/signals.c" -o "signals$o.exe"
  check "run signals-$o" "ALL PASSED" sh "$run" "signals$o.exe"
  check "build ipc-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/libc/ipc.c" -o "ipc$o.exe"
  check "run ipc-$o" "ALL PASSED" sh "$run" "ipc$o.exe"
  check "build pthreads-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/libc/threads.c" -o "pthr$o.exe"
  check "run pthreads-$o" "ALL PASSED" sh "$run" "pthr$o.exe"
  # The socket library on the loopback interface, when the sysroot has it.
  if [ -f "${SYSROOT:-$BIN/../i386-msdos}/lib/libsocket.a" ]; then
    check "build netloop-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/net/loopback.c" -lsocket -o "netloop$o.exe"
    check "run netloop-$o" "ALL PASSED" sh "$run" "netloop$o.exe"
    check "build watt-$o" "" "$BIN/clang" --target=i386-pc-msdos $sys -$o "$tests/net/watt.c" -lsocket -o "watt$o.exe"
    check "run watt-$o" "ALL PASSED" sh "$run" "watt$o.exe"
    # <tcp.h> must also work in C++ programs.
    check "build watt-cxx-$o" "" "$BIN/clang++" -x c++ --target=i386-pc-msdos $sys -$o "$tests/net/watt.c" -lsocket -o "wattxx$o.exe"
  fi
  if [ -z "${NO_CXX:-}" ]; then
    check "build cxx-$o" "" "$BIN/clang++" --target=i386-pc-msdos $sys -$o "$tests/dos32/cxx.cpp" -o "cxx$o.exe"
    check "run cxx-$o" "PASS dos32 cxx" sh "$run" "cxx$o.exe"
    check "build threads-$o" "" "$BIN/clang++" --target=i386-pc-msdos $sys -$o "$tests/dos32/threads.cpp" -o "threads$o.exe"
    check "run threads-$o" "PASS dos32 threads" sh "$run" "threads$o.exe"
  fi
done
echo "== 32-bit DOS: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
