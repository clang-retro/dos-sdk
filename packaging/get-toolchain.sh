#!/bin/sh
# This script moved to clang-retro/toolchain (packaging/get-toolchain.sh). This copy
# downloads the current one and runs it with the same arguments, so that
# old links and scripts keep working.
set -e
u=https://raw.githubusercontent.com/clang-retro/toolchain/main/packaging/get-toolchain.sh
t=$(mktemp)
trap 'rm -f "$t"' EXIT
curl -fsSL --retry 5 -o "$t" "$u"
sh "$t" "$@"
