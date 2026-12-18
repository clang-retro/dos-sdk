#!/bin/sh
# Install the clang-retro compiler and the sysroots of the targets you name.
#
#   curl -fsSL https://clang-retro.github.io/install.sh | sh -s -- atari
#
#   install.sh [-p PREFIX] [-t TAG] [-l] TARGET...
#
#   TARGET     a target name from "install.sh -l" (such as dos, win32, amiga,
#              atari), a sysroot name (such as m68k-atari-tos), or "all"
#              (all of the sysroots of the release)
#   -p PREFIX  where to install. Default: /opt/clang-retro for root,
#              else ~/.local/opt/clang-retro
#   -t TAG     release tag: nightly (default) or a release such as v0.2.0
#   -l         list the targets and stop
#
#   URL        the base URL of the release files (default: the GitHub
#              release TAG of clang-retro/dos-sdk; file:// is permitted)
#
# The compiler goes in PREFIX/bin. Each sysroot goes where the compiler and
# its --config files look for it: PREFIX/NAME, or PREFIX/sysroots/NAME for
# the Windows and Mac OS sysroots. A second run adds sysroots and replaces
# the ones you name again. Every file is checked against SHA256SUMS.
#
# Needs curl, tar, xz and sha256sum (or shasum). Linux x86_64 only.
set -eu

tag=nightly prefix= list=
# Print the usage line and stop.
usage() { echo "usage: install.sh [-p PREFIX] [-t TAG] [-l] TARGET..." >&2; exit 2; }

# Print the sysroot names of target $1, or nothing if $1 is unknown.
sysroots_of() {
  case $1 in
  dos)       echo i8086-msdos i386-msdos ;;
  win16)     echo i8086-msdos ;;
  win32)     echo win9x-msvcrt win9x-crtdll win2k-xp win32-picolibc win-vista win-vista-x64 winxp-x64 win-arm64 win-armv7 win-mips win-alpha ;;
  amiga)     echo m68k-amigaos ;;
  atari)     echo m68k-atari-tos ;;
  cdi)       echo m68k-cdi ;;
  irix)      echo mips-sgi-irix ;;
  solaris)   echo sparc-sun-solaris i386-pc-solaris ;;
  bsd)       echo i386-unknown-freebsd i386-unknown-netbsd ;;
  sco)       echo i386-pc-sco ;;
  aix)       echo powerpc-ibm-aix i386-ibm-aixps2 ;;
  macos)     echo macos-classic ;;
  macosx)    echo macosx10.0 macosx10.4 macos11 ;;
  esac
}
targets="dos win16 win32 amiga atari cdi irix solaris bsd sco aix macos macosx"

# Print the directory, below the prefix, of sysroot $1.
place_of() {
  case $1 in
  win*|mac*) echo "sysroots/$1" ;;
  *) echo "$1" ;;
  esac
}

while getopts p:t:lh o; do
  case $o in
  p) prefix=$OPTARG ;;
  t) tag=$OPTARG ;;
  l) list=1 ;;
  *) usage ;;
  esac
done
shift $((OPTIND - 1))

if [ -n "$list" ]; then
  for t in $targets; do printf '%-8s %s\n' "$t" "$(sysroots_of "$t")"; done
  exit 0
fi
[ $# -gt 0 ] || usage
[ "$(uname -s)-$(uname -m)" = Linux-x86_64 ] ||
  { echo "error: the toolchain runs on Linux x86_64 only; use the Docker image" >&2; exit 1; }

if [ -z "$prefix" ]; then
  if [ "$(id -u)" = 0 ]; then prefix=/opt/clang-retro; else prefix=$HOME/.local/opt/clang-retro; fi
fi

# Turn the targets into a list of sysroot names.
want= all=
for t in "$@"; do
  case $t in
  all) all=1; for a in $targets; do want="$want $(sysroots_of "$a")"; done ;;
  *)
    s=$(sysroots_of "$t")
    [ -n "$s" ] || s=$t   # not a target name: take it as a sysroot name
    want="$want $s" ;;
  esac
done
want=$(printf '%s\n' $want | awk '!seen[$0]++' | tr '\n' ' ')

url=${URL:-https://github.com/clang-retro/dos-sdk/releases/download/$tag}
# sha: run sha256sum, or shasum -a 256 where there is no sha256sum.
if command -v sha256sum >/dev/null; then sha() { sha256sum "$@"; }; else sha() { shasum -a 256 "$@"; }; fi
for c in curl tar xz; do
  command -v $c >/dev/null || { echo "error: install $c first" >&2; exit 1; }
done

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Download file $1 of the release into $tmp and check it against SHA256SUMS.
fetch() {
  sum=$(awk -v f="$1" '$2 == f || $2 == "*" f { print $1 }' "$tmp/SHA256SUMS")
  [ -n "$sum" ] || { echo "error: $tag has no $1 (try install.sh -l)" >&2; exit 1; }
  echo "Downloading $tag/$1" >&2
  curl -fSL# --retry 5 -o "$tmp/$1" "$url/$1"
  (cd "$tmp" && echo "$sum  $1" | sha -c - >/dev/null) ||
    { echo "error: $1 does not match SHA256SUMS" >&2; exit 1; }
}

curl -fsSL --retry 5 -o "$tmp/SHA256SUMS" "$url/SHA256SUMS"
# With "all", keep only the sysroots that this release has.
if [ -n "$all" ]; then
  have=
  for s in $want; do
    grep -q " \*\{0,1\}clang-retro-sysroot-$s\.tar\.xz\$" "$tmp/SHA256SUMS" && have="$have $s"
  done
  want=$have
fi
mkdir -p "$prefix"

# 1. The compiler, unless the prefix already has the one of this release.
core=clang-retro-core-linux-x86_64.tar.xz
have=$(cat "$prefix/.clang-retro-core" 2>/dev/null || true)
need=$(awk -v f="$core" '$2 == f { print $1 }' "$tmp/SHA256SUMS")
if [ -z "$need" ] || [ "$have" != "$need" ]; then
  fetch "$core"
  rm -rf "${prefix:?}/bin" "$prefix/lib" "$prefix/share"
  tar -C "$prefix" --strip-components=1 -xJf "$tmp/$core"
  echo "$need" > "$prefix/.clang-retro-core"
  rm -f "$tmp/$core"
fi

# 2. The sysroots. Each archive holds one directory, NAME.
for s in $want; do
  f=clang-retro-sysroot-$s.tar.xz
  fetch "$f"
  d=$prefix/$(place_of "$s")
  rm -rf "$d"
  mkdir -p "$(dirname "$d")"
  tar -C "$(dirname "$d")" -xJf "$tmp/$f"
  rm -f "$tmp/$f"
done

echo "Installed in $prefix:$(printf ' %s' $want)" >&2
case :$PATH: in
*:"$prefix/bin":*) ;;
*) echo "Add the compiler to PATH:  export PATH=\"$prefix/bin:\$PATH\"" >&2 ;;
esac
