# Size benchmark

`bench/size/run.sh` builds a few C and C++ programs (printf and iostream
hello worlds, strings and vectors, virtual classes and templates,
exceptions) with clang-retro, Open Watcom 2, Digital Mars C++ and gcc-ia16 in
the tiny, small and large models, runs them in emu2, and records the file,
code and data sizes. See `bench/size/README.md`.

<!-- include bench/size/README.md -->

