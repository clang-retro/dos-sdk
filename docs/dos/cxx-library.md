# C++ library parts that need setup

This page tells which parts of libc++ need a special memory model or
data files on DOS. For the C++ basics, refer to [C++](cxx.md).

## C++ standard

clang compiles C++98 to C++26 (`-std=c++26` or `-std=c++2c`) for all
memory models. libc++ gives the C++26 library parts that upstream libc++
has. The 16-bit libraries have the thread parts too, on cooperative
threads (refer to [Threads](threads.md)). `std::execution` is not
available, because libc++ does not have it.

## Coroutines

C++20 coroutines (`co_await`, `co_yield`, `co_return`) work in all
memory models. The coroutine frame is on the heap, and it uses the
default data pointer of the model (near or far). A compiler older than
the fix for far memory models makes code that fails in the medium model
at `-O0` and in the compact, large and huge models.

## `std::format` and `std::print`

In the tiny, small and compact models, a floating-point argument of
`std::format` is passed through a handle. Thus the code that formats
floating-point values links only when the program formats a
floating-point value. A program that formats only integers, strings and
ranges fits in the 64 KiB code segment of these models.

The code that formats floating-point values is approximately 15 KiB. A
program that formats a `float` or a `double` fits in the tiny and small
models with `-Os`. At `-O0` and `-O2`, and in the compact model, it is
usually more than 64 KiB of code. Then use the medium, large, huge or
huge16 model. In these models, each module can have more than one code
segment.

### Text is not Unicode

The C++ library of the 16-bit systems is built without Unicode support.
DOS, CP/M-86, 16-bit OS/2 and 16-bit Windows use code pages, not UTF-8.
Also, the Unicode tables of `std::format` are approximately 14 KB, and
the tiny model does not have space for them.

This has these effects:

- The width of a string is its length in bytes. A character from code
  page 437 or 850 has a width of 1, which is correct for the screen.
- A UTF-8 string gets the incorrect width when it is padded. For
  example, `std::format("{:4}", "é")` adds 2 spaces, not 3, because the
  UTF-8 `é` has 2 bytes.
- The `?` (debug) format escapes only the control characters and DEL.
  All bytes above 127 are printable.

The 32-bit DOS library has Unicode support.

## `std::random_device`

`std::random_device` gets its numbers from `getentropy()` in the C
library. `getentropy()` mixes timing noise from the 8253/8254 timer, the
time stamp counter (on CPUs that have one) and the BIOS clock. The
numbers are good seeds for a random number engine. Do not use them for
cryptography on an 8088 PC: on that CPU, most of the noise comes from
the start time of the program.

`entropy()` returns 0, because the source is not a hardware random
number generator. The token must be `"/dev/urandom"` (the default).

## Time zone database

The time zone database (`std::chrono::get_tzdb()`, `locate_zone()`,
`zoned_time` and `current_zone()`) is in `libc++experimental.a`. Compile
and link with `-fexperimental-library`. The C++ libraries of CP/M-86 and
16-bit OS/2 do not have the time zone database.

The library reads the IANA time zone data from two files:

| File | Contents |
| --- | --- |
| `tzdata.zi` | The zones, the links and the rules |
| `LEAP-SEC.LIS` | The leap seconds (`leap-seconds.list`, with an 8.3 name) |

The sysroot has these files in `share/zoneinfo/`. Copy them to the
computer that runs the program. The library looks for them in this
order:

1. The directory in the `TZDIR` environment variable.
2. `C:\ZONEINFO\`.

`current_zone()` uses the IANA name in the `TZ` environment variable
(for example, `SET TZ=Europe/London`). If `TZ` is not set, or the name
is not in the database, it uses UTC. The C library also uses UTC when
`TZ` is not set.

The database takes approximately 300 KB of memory. Thus:

- The tiny, small, medium, compact and large models cannot load it,
  because `malloc` has only one 64 KiB heap segment in these models.
- The huge and huge16 models can load it, but a program that also uses
  `zoned_time` or `std::format` is more than 400 KB. Then the code and the
  database do not fit in 640 KB of conventional memory together.
- 32-bit DOS has no such limit. Use it for programs that convert
  between time zones.

The data in `share/zoneinfo/` is in the public domain. It comes from the
IANA time zone database, version 2026e. To update it, replace the two
files in `zoneinfo/` of this repository with the files from a newer
release.
