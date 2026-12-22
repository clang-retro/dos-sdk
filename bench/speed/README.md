# Speed benchmark

Builds small C kernels (sieve, CRC-32, 32-bit arithmetic, memory
functions, sort, matrix product, software float, sprintf, structs) for
the size-limited targets, runs each one in an emulator that counts the
work, and compares clang-retro with a reference compiler where one is
available.

```sh
T=~/clang-retro WATCOM=~/ow CC65=/usr/bin GCC68K=m68k-linux-gnu-gcc \
EMU2=~/emu2/emu2 NTVCM=~/cpm-sdk/tools/ntvcm/ntvcm sh bench/speed/run.sh
```

Results go to `out/speed.csv`. `size-multi.sh` builds the programs of
`bench/size` for the other targets. The method and the tools are in
[docs/dev/speed.md](../../docs/dev/speed.md). The results of 21 December
2026 are in `results/`. CI fails a toolchain build that makes these
programs larger or slower than `results/baseline.csv`.
