# Toolchain packages and CI

`packaging/` builds the toolchain packages (clang, lld, the LLVM tools,
JWlink and every sysroot, for Linux and Windows hosts), and GitHub Actions
runs it:

- `.github/workflows/toolchain.yml` builds both packages and runs
  `packaging/smoke-test.sh` on them in emu2 and Wine, for every push to
  `main` and every pull request here. clang-retro/llvm, picolibc, JWlink,
  win16-sdk and win32-sdk call it for their own pull requests, with their commit in place of the
  default branch. Run it by hand (Actions > Toolchain > Run workflow) for
  other branches; the packages are the run's artifacts.
- `.github/workflows/release.yml` publishes them: a tag `v*` pushed here
  makes a release of that name, and the `nightly` pre-release is rebuilt
  every night when a source repository has changed. The source
  repositories are the repositories of the `sources` line in the release
  notes. Besides the packages it has the Linux package without its
  sysroots (`clang-retro-core-linux-x86_64.tar.xz`, for
  `packaging/install.sh`) and `SYSROOTS.txt`. Refer to
  [Sysroot releases](#sysroot-releases).
  Then the `docker` job makes one image for each target of
  `packaging/install.sh` and pushes it to `ghcr.io/clang-retro/TARGET`
  (refer to [Installing](../install.md)).

## Sysroot releases

The Toolchain workflow builds all the sysroots together. Then the Release
workflow puts each sysroot alone (`clang-retro-sysroot-NAME.tar.xz`) in
the release of the same tag in the repository that owns it:

| Repository | Sysroots |
| --- | --- |
| dos-sdk | `i8086-msdos`, `i386-msdos` |
| win32-sdk | the Windows sysroots |
| amiga-sdk | `m68k-amigaos` |
| atari-sdk | `m68k-atari-tos` |
| cdi-sdk | `m68k-cdi` |
| unix-sdk | `mips-sgi-irix`, the Solaris and BSD sysroots |
| sco-sdk | `i386-pc-sco` |
| aix-sdk | `powerpc-ibm-aix`, `i386-ibm-aixps2` |
| macosx-sdk | `macosx10.0`, `macosx10.4`, `macos11` |
| mac-sdk | `macos-classic` |

`packaging/sysroots.txt` is the list. To give a new sysroot to a
repository, add a line to it.

`packaging/deploy-sysroots.sh` does the upload. Each repository release
has the sysroot archives and its own `SHA256SUMS`. The tag of the release
is on the repository commit that the sysroots came from. For the nightly,
the script replaces the files in place, so the links do not change.

The upload needs the `SYSROOT_DEPLOY_TOKEN` secret of dos-sdk. This token
must have "Contents: write" access to the repositories in the list. If the
secret is not set, or if an upload fails, the sysroot stays in the dos-sdk
release and the workflow gives a warning.

The dos-sdk release has `SYSROOTS.txt`, with one line `NAME REPOSITORY`
for each sysroot. `install.sh`, `get-toolchain.sh` and the
`setup-toolchain` action read it to find each sysroot. Releases without
`SYSROOTS.txt` (the releases before this change) have all the sysroots in
dos-sdk.

## Using the nightly instead of building

Other repositories' CI, and anyone who only needs the compiler, can take
the nightly instead of building the suite. The nightly's assets are
replaced in place, so its links (such as
`https://github.com/clang-retro/dos-sdk/releases/download/nightly/clang-retro-linux-x86_64.tar.xz`)
do not change.

```yaml
# In a workflow: unpacks the Linux package, puts bin on PATH and sets
# $CLANG_RETRO to it.
- uses: clang-retro/dos-sdk/.github/actions/setup-toolchain@main
- run: clang --config=winxp.cfg -O2 hello.c -o hello.exe
# Only some sysroots, into a directory of your choice:
- uses: clang-retro/dos-sdk/.github/actions/setup-toolchain@main
  with:
    sysroots: i8086-msdos,win2k-xp
    path: sysroots
```

```sh
packaging/get-toolchain.sh ~/clang-retro                  # the Linux package
packaging/get-toolchain.sh -H windows ~/clang-retro-win   # the Windows one
packaging/get-toolchain.sh -s win2k-xp,i8086-msdos ~/sysroots
packaging/get-toolchain.sh -t v0.2.0 ~/clang-retro        # a release
```

Each checks the files against the `SHA256SUMS` of the release that has
them. A sysroot comes from the release of its repository (refer to
[Sysroot releases](#sysroot-releases)).

The LLVM build is the slow part. On GitHub's runners, a cold build
takes about 35 minutes for Linux and more for Windows. Each LLVM commit
is built once per host and kept in the Actions cache, and ccache makes a new commit quick. A cold
Windows build that does not fit in one job stops in time to save its
ccache, so running the workflow again finishes it.

The scripts also work outside CI, one step each:

```sh
LLVM_SRC=~/llvm PREFIX=$PWD/llvm-linux sh packaging/build-llvm.sh linux
LLVM_SRC=~/llvm PREFIX=$PWD/llvm-windows sh packaging/build-llvm.sh windows
JWLINK_SRC=~/jwlink sh packaging/build-jwlink.sh linux bin/jwlink
JWLINK_SRC=~/jwlink sh packaging/build-jwlink.sh windows bin/jwlink.exe
MINGW_SRC=~/mingw-w64 WIN32_SDK=~/win32-sdk sh packaging/build-widl.sh linux widl-linux
MINGW_SRC=~/mingw-w64 WIN32_SDK=~/win32-sdk sh packaging/build-widl.sh windows widl-windows
BIN=$PWD/llvm-linux/bin LLVM_SRC=~/llvm PICOLIBC_SRC=~/picolibc \
  WIN16_SDK=~/win16-sdk WIN32_SDK=~/win32-sdk \
  MINGW_SRC=~/mingw-w64 LIBUNICOWS_SRC=~/libunicows-1.1.2 \
  sh packaging/build-sysroot.sh i8086-msdos sysroots/i8086-msdos   # and so on
LLVM_PREFIX=$PWD/llvm-linux JWLINK=bin/jwlink SYSROOTS=$PWD/sysroots \
  WIDL_DIR=$PWD/widl-linux LLVM_SRC=~/llvm PICOLIBC_SRC=~/picolibc JWLINK_SRC=~/jwlink \
  WIN16_SDK=~/win16-sdk WIN32_SDK=~/win32-sdk \
  sh packaging/assemble.sh linux clang-retro-linux-x86_64
```

The DOS sysroot is built with the JWlink in `BIN`, so put `jwlink` there
first. `packaging/README.md` is the README inside the package.

