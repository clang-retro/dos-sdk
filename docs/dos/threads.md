# Threads

DOS has no threads. The C library switches the threads itself. The
threads are cooperative: one thread runs at a time. A thread runs until it
calls a function that waits. Then the next thread runs.

C programs use `<pthread.h>`. C++ programs use `std::thread`,
`std::jthread`, the mutexes, the condition variables, `std::call_once`,
the futures, atomic `wait` and `notify`, `std::latch`, `std::barrier`, the
semaphores and `thread_local`. These work in every memory model, with and
without `-fexceptions`. 16-bit Windows programs have no threads.

```sh
clang++ --target=i8086-pc-msdos -mcmodel=large -std=c++26 -Os app.cpp -o app.exe
```

## When other threads run

| Function | When it lets other threads run |
| --- | --- |
| `pthread_join`, `std::thread::join` | Until the thread ends |
| `pthread_mutex_lock`, `std::mutex::lock` | While another thread has the mutex |
| `pthread_cond_wait`, `std::condition_variable::wait` | Until a signal |
| `std::atomic::wait`, `std::latch::wait`, `std::barrier::arrive_and_wait`, `std::counting_semaphore::acquire` | Until the value changes |
| `sched_yield`, `std::this_thread::yield` | One time |
| `nanosleep`, `usleep`, `sleep`, `std::this_thread::sleep_for` | Until the time passes |

A thread that does not call these functions stops all other threads. In
a long loop, call `std::this_thread::yield`. A new thread starts when the
thread that made it waits. `std::thread::hardware_concurrency` gives 1.

When no other thread can run, a wait gives the time to the multitasker
(INT 2Fh, AX=1680h). This makes DOSBox, Windows and OS/2 faster.

Do not call a function that waits from an interrupt handler.

## Stacks

Each thread has a stack of its own. Use `pthread_attr_setstacksize`
for a different size. `std::thread` always uses the default size.

- In the tiny, small and medium models, a stack is 8 KiB, in DGROUP with
  the data and the near heap. Each thread takes 8 KiB of the 64 KiB of
  DGROUP. When DGROUP is full, `pthread_create` gives `EAGAIN` and
  `std::thread` throws `std::system_error`.
- In the compact, large and huge models, a stack is 16 KiB, in a segment
  of its own (at most 64 KiB). The segment is a memory block from DOS, so
  the number of threads is limited only by the free conventional memory.
  While a thread runs, SS
  is not DS. The compiler reaches local variables and the arguments that
  the caller copies through SS in these models, and the C library and the
  exception unwinder do too.

C++ code with exceptions that you compile without optimization (`-O0`)
uses much stack. Make the work of a thread small, or compile with
optimization.

Assembly code that runs in a thread of a far-data model must not read the
stack through DS.

## Thread-local variables

`thread_local` and `_Thread_local` variables use emulated TLS: each
access is a call to `__emutls_get_address`. A thread gets its own copy of
a variable at its first access. The copies come from the near heap
(DGROUP) in all models. The destructors of C++ `thread_local` objects run
when the thread ends.

## Exceptions

With `-fexceptions`, each thread has its own list of the frames that can
catch or clean up. A thread can throw and catch while other threads do
too. An exception that leaves the function of a `std::thread` calls
`std::terminate`, as in standard C++. `std::async` and `std::promise`
carry an exception to the thread that calls `get`.

## Size

The thread support in libc++ makes each C++ program about 1.2 KB larger
in the small model at `-Os`, also when the program makes no threads:
the static locals and the streams lock a mutex. The thread switch and the
code that ends a thread link only when the program calls
`pthread_create` (`std::thread` does).

## Not available

- `std::execution` (P2300: senders, receivers and `run_loop`). libc++
  does not have it yet, on any system.
- C11 `<threads.h>`. Use `<pthread.h>` or `std::thread`.
