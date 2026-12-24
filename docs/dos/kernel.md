# Process kernel

The process kernel is a resident program for 16-bit DOS. When it is
complete, it will give DOS programs `fork`, `waitpid`, pipes and signals
between processes, and it will run processes at the same time on the
timer interrupt.

This version is the fourth step. It gives `fork`, `_exit`, `waitpid`,
`sched_yield`, pipes, signals between processes and process groups, and
it switches processes on the timer interrupt. Without the kernel, `fork`
and `pipe` fail with `ENOSYS`.

## Files

| File | CPU | Use |
| --- | --- | --- |
| `KERNEL.COM` | Any | The loader. Run this file. |
| `KERNEL.086` | 8088, 8086 | The kernel image for these CPUs |
| `KERNEL.286` | 80286 | The kernel image for this CPU |
| `KERNEL.386` | 80386 and later | The kernel image for these CPUs |

DOS runs only `.COM`, `.EXE` and `.BAT` files. `KERNEL.COM` finds the
CPU class, then runs the image for that class from its own directory.
Keep the four files in the same directory.

## Commands

| Command | Result |
| --- | --- |
| `KERNEL` | Loads the kernel. If a kernel is resident, it shows a message. |
| `KERNEL /S` | Shows the image, the interface version, the PSP segment and the timer ticks of the resident kernel. |
| `KERNEL /U` | Unloads the resident kernel. |
| `KERNEL /?` | Shows the commands. |

Exit codes: 0 is success, 1 is an error, and 2 means that no kernel is
resident.

`KERNEL /U` fails if another resident program hooked INT 08h or INT 2Fh
after the kernel. Unload that program first. It also fails while the
processes of a session run.

## Processes

The kernel needs an XMS driver, for example HIMEM.SYS. Without one, the
kernel loads, but `fork` fails with `ENOMEM`.

A session starts when a program calls `fork`, `pipe` or `setpgid` the
first time. That program
is the first process of the session. All processes of a session use the
same conventional memory. When the kernel switches processes, it copies
the memory of the old process to XMS, and the memory of the new process
from XMS. The copy starts at the memory block of the first process and
stops at the end of the last block in use. Thus each process has its own
data, stack, heap and DOS memory blocks.

The kernel keeps these items for each process:

- The memory image and the DOS memory block chain.
- The stack pointer.
- The disk transfer address (DTA).
- The process ID, the parent, the process group and the exit status.
- The number of its handles to each pipe end.

A child gets copies of the open file handles of its parent. Parent and
child share the file position, as on Unix. A child closes its handles
when it ends.

When a process ends, its children go to the first process. When the
first process ends, the session ends and the kernel stops all the other
processes.

These limits apply:

- A session has a maximum of 16 processes.
- Process IDs of children are 2 to 5Fh. The first process keeps its PSP
  segment as its ID.
- A process that does not run DOS code is stopped after its time slice
  of 2 timer ticks (about 110 ms).

## Switches

A process gives the processor to the next process in these cases:

- It waits in `waitpid`.
- It reads an empty pipe, or writes to a full pipe.
- It calls `sched_yield`, `sleep`, `nanosleep` or a thread wait.
- It ends.
- Its time slice ends, and the code that the timer interrupted can stop.
- It waits for a key in DOS, or calls INT 28h itself (see below).

The kernel stops the interrupted code only when all these conditions are
true:

- The code is in the memory of the process. The kernel does not stop
  DOS, the BIOS, a device driver or another resident program.
- DOS is not busy: the InDOS flag and the critical error flag are 0.
- The kernel itself does not run.

DOS calls INT 28h while it waits for a key (INT 21h functions 01h to
0Ch, and a read from the console). The kernel hooks INT 28h. It gives
the processor to the next process when one of these conditions is true:

- DOS calls INT 28h for a program of the running process (InDOS is 1),
  and the kernel swaps the DOS swappable data area (SDA).
- The code of the running process calls INT 28h itself (InDOS is 0).

The SDA has the state of DOS for a call: the InDOS flag, the current
PSP, the disk transfer address, the error data and the DOS stacks. The
kernel keeps one copy of the SDA for each process, after the image of
the process in its XMS block. Thus a process can stop in DOS while the
other processes use DOS. The kernel gets the SDA from INT 21h 5D06h. It
does not swap the SDA on DOS 4.x, which has more than one area, or when
the SDA is larger than 4 KiB. Then a process that waits for a key in DOS
keeps the processor until the key comes.

A process that waits for a key in the BIOS (INT 16h) keeps the processor
until the key comes. The timer does not stop the BIOS.

The kernel keeps the state of the math coprocessor (8087 and later) for
each process: the registers, the control word and the status word. It
saves the state with FSAVE after the image of the process in its XMS
block, and loads it with FRSTOR. The kernel finds the coprocessor when it
loads. Without a coprocessor, it does not save a state.

The C library calls the kernel. A program uses the usual POSIX calls:
`fork`, `waitpid`, `wait`, `_exit`, `exit`, `getpid`, `getppid`,
`sched_yield`, `pipe`, `kill`, `killpg`, `sigqueue`, `setpgid`,
`setpgrp`, `getpgid`, `getpgrp`, the `exec` functions, `posix_spawn`,
`posix_spawnp` and the `spawn` functions.

## Programs

A process can run another DOS program. The program does not have to use
the kernel or the C library. DOS loads it (INT 21h 4B00h) into the free
memory of the process. Thus the program is a part of the memory image of
the process, and the other processes continue while it runs.

- `execve` and the other `exec` functions run the program in place of
  the process. When the program ends, the process ends with the exit
  code of the program, and `waitpid` in the parent gets that code.
- `posix_spawn` and `posix_spawnp` fork. The child does the file actions
  and the attributes, then runs the program as `execve` does. The parent
  gets the process ID at once.
- `spawn` with `P_NOWAIT` forks and runs the program in the child, as
  `posix_spawn` does. `P_WAIT` and `system` run the program in the
  calling process and wait for its end. The other processes continue.
- The program gets the open handles of the process, also the pipe
  handles. The kernel serves its pipe reads and writes.
- A signal that is not quiet ends a process that runs a program in its
  place. The wait status tells the signal.

The kernel keeps these items of DOS for each process: the current PSP,
the disk transfer address, and the vectors of INT 22h, 23h and 24h.
While a session runs, the kernel holds the free memory blocks below the
first process, so that DOS cannot put a part of a program there.

These limits apply:

- A program that a process runs cannot start a session of its own. A
  program of the C library then runs as a plain DOS program: `fork` fails
  with `ENOSYS`.
- The program must not hook other interrupts, for example the timer or
  the keyboard. It must not stay resident.
- The kernel copies the full memory image when it switches processes. A
  large program makes the switches slower.

Without the kernel, `posix_spawn` runs the program to its end, then
returns. The C library does the file actions on its own handles before,
and puts the handles back after. `waitpid` then gives the exit code.

## Pipes

A pipe has two DOS handles of the NUL device, one for each end. The
kernel serves the INT 21h calls on these handles: read (3Fh), write
(40h), close (3Eh) and force duplicate (46h). Other calls go to DOS.
Thus `dup`, `dup2` and `fork` work on pipe handles, as on other handles.

- Each pipe has a buffer of 1024 bytes. A session has a maximum of 8
  pipes.
- A read of an empty pipe waits until a process writes. When no process
  has a handle to the write end, the read returns 0 bytes (the end of the
  data).
- A write to a full pipe writes the bytes that fit, then waits until a
  process reads. It returns when all the bytes are written.
- A write when no process has a handle to the read end fails with
  `EPIPE`, and the kernel sends `SIGPIPE` to the writer.
- An end closes when the last handle to it closes, in any process.
- Pipe data is binary. The C library does not change line ends.

A process that waits for a pipe continues only when it runs its read or
write again. Thus the kernel goes back to the `INT 21h` instruction of
the caller. A program must call INT 21h with that instruction, not with a
far call to the handler.

## Signals

`kill` to another process of the session goes to the kernel. The kernel
sets the signal in a table of the C library in the image of the target
process. The C library of that process runs the action of the signal
after its next DOS call or kernel call.

- `SIGKILL` ends a child at once, also when it runs code that does not
  call DOS.
- A signal stops a wait of the target in `waitpid` or on a pipe. The
  wait fails with `EINTR`. `waitpid` waits again when no signal handler
  ran.
- `SIGCHLD`, `SIGURG`, `SIGWINCH` and `SIGCONT` do not stop a wait.
- When a child ends, the kernel sends `SIGCHLD` to its parent.
- A child that a signal ended has the signal in its wait status:
  `WIFSIGNALED` and `WTERMSIG` tell it.
- `kill` with process ID 0 sends to the process group of the caller,
  with -1 to all the other processes, and with a value less than -1 to a
  process group.

A process group has the process ID of its first member. A child of
`fork` is in the group of its parent. `setpgid` can move the caller or
its child to a new group, or to a group of the session.

## 32-bit programs

A 32-bit DOS program (DOS/32A) does not use `KERNEL.COM`. The C library
has the same kernel, and the same calls work: `fork`, `waitpid`,
`sched_yield`, `pipe`, `kill`, the process groups, the `exec` functions,
`posix_spawn` and `spawn` with `P_NOWAIT`. The processes are copies of
one program in one DOS/32A instance.

- A session starts when the program calls `fork`, `pipe`, `setpgid` or
  `posix_spawn` the first time. The kernel then takes three quarters of
  the free heap for its state and the save areas of the processes.
- When the kernel switches processes, it copies the data, the BSS, the
  stack, the heap, the transfer buffer and the file table of the old
  process to its save area. Then it copies those of the new process back.
- The kernel hooks the timer (IRQ 0) in protected mode. It switches
  processes after 2 timer ticks, only when the timer stopped the code of
  the program on the stack of the program. It keeps the state of the
  math coprocessor for each process.
- A pipe has a buffer of 4096 bytes. A session has a maximum of 8 pipes
  and 16 processes.

These limits apply:

- A program that a process runs (INT 21h 4B00h) runs in real mode. No
  other process runs until it ends. Thus no signal can end it.
- The kernel does not switch on INT 28h. A process that waits for a key
  in DOS keeps the processor until the key comes.
- When a standard handle of the process is a pipe end, the program gets
  a temporary file in its place. Before the program runs, the process
  reads a read end to its end into the file. After the program ends, the
  process writes the file of a write end to the pipe.

## Interface

A program calls the kernel with INT 2Fh: AH = CBh, AL = the function.
`kernel/kernel.h` has the constants.

| AL | Function | In | Return values |
| --- | --- | --- | --- |
| 00h | Install check | - | AL = FFh, BX = 4352h ("CR"), CX = the CPU class of the image (86, 286 or 386), DX = the interface version (DH major, DL minor) |
| 01h | Status | - | AX = 0, CX:BX = the timer ticks since the kernel loaded, DX = the PSP segment of the kernel |
| 02h | Unload | - | AX = 0 when the kernel unloaded |
| 03h | Fork | BX = the process ID of the caller | Parent: AX = the process ID of the child. Child: AX = 0, BX = its own process ID |
| 04h | Exit | BX = the wait status | A child does not return. The first process, or a program without children, gets AX = 0 and then exits through DOS |
| 05h | Wait | BX = a process ID, or FFFFh for any child; CX = 1 to not wait | AX = the process ID, DX = its wait status; or AX = 0 when CX = 1 and no child ended |
| 06h | Yield | - | AX = 0 |
| 07h | Pipe | - | AX = the read handle, DX = the write handle |
| 08h | Signal table | ES:BX = the table of pending signals (one byte for each signal), CX:DX = the flag byte of that table | AX = 0 |
| 09h | Kill | BX = a process ID, 0, FFFFh or minus a process group; CX = the signal, 0 for a check only | AX = 0, DX = 1 when the caller is one of the targets |
| 0Ah | Set process group | BX = a process ID (0 for the caller), CX = a group (0 for the same as the process ID) | AX = 0 |
| 0Bh | Get process group | BX = a process ID (0 for the caller) | AX = the process group |
| 0Ch | Exec | BX = 1 when the caller starts a program in place of itself, 0 when that program did not start | AX = 0 |

Functions 07h, 08h and 0Ah start a session when none runs.

On an error, the kernel sets the carry flag and puts the error code in
AX:

| AX | Name | Cause |
| --- | --- | --- |
| 1 | `KERNEL_EBUSY` | Unload: another program hooked an interrupt after the kernel |
| 2 | `KERNEL_ENOXMS` | Fork: no XMS driver |
| 3 | `KERNEL_ENOMEM` | Fork: not sufficient XMS memory |
| 4 | `KERNEL_EAGAIN` | Fork: the process table is full. Unload: processes run |
| 5 | `KERNEL_ECHILD` | Wait: no child matches |
| 6 | `KERNEL_EINVAL` | The function is not known, or a value is not correct |
| 7 | `KERNEL_ESRCH` | Kill and the process group calls: no process matches |
| 8 | `KERNEL_EMFILE` | Pipe: DOS has no free handle |
| 9 | `KERNEL_EINTR` | Wait: a signal came |
| 10 | `KERNEL_EPERM` | Set process group: the group is not in the session |

A read or a write of a pipe returns a DOS error with the carry flag set:
6Dh when no process can read the pipe, F0h when a signal came, and 05h
for the wrong end.

The interface version is 0.5. Version 0.5 adds function 0Ch and the
programs that a process runs. Version 0.4 added functions 07h to 0Bh and
the INT 21h pipe calls. Version 0.3 added the switches on the timer to
the functions of version 0.2. Version 0.1 had functions 00h to 02h only.

If no kernel is resident, the install check returns AL = 00h, or a value
other than FFh in AL with BX not equal to 4352h.

## Build and test

The toolchain package has the four files in `i8086-msdos/bin`.
`kernel/build.sh` builds them with the 16-bit DOS sysroot:

    BIN=/path/to/bin SYSROOT=/path/to/i8086-msdos OUT=kernel-bin sh kernel/build.sh

`tests/run-kernel-tests.sh` builds the kernel and the test programs, and
runs them in DOSBox. `tests/kernel/fork.c` tests the processes in each
memory model, `tests/kernel/preempt.c` tests the switches on the timer,
`tests/kernel/pipe.c` tests the pipes, the signals and the process
groups, and `tests/kernel/exec.c` tests `exec`, `posix_spawn` and
`spawn` with the plain DOS program `tests/kernel/exechild.c`,
`tests/kernel/fpu.c` tests the state of the math coprocessor on a
switch, and `tests/kernel/idle.c` tests the switches on INT 28h. The
script
also runs these tests as 32-bit programs when the 32-bit sysroot is
there. emu2 does not keep a program resident (INT 21h
31h), so the test does not run in emu2.

## Plan

Done:

1. `fork`, `_exit` and `waitpid`. Processes switch only when they wait.
2. Switches on the timer interrupt, only when DOS and the BIOS are not
   busy.
3. Pipes, inherited file handles and signals between processes.
4. `exec`, `posix_spawn` and `spawn` with `P_NOWAIT`.
5. The same interface in the 32-bit C library.
6. The state of the math coprocessor for each process, and switches
   while a process waits for a key in DOS (INT 28h).

The next steps are these:

1. Processes on the 8088 without XMS (EMS or a swap file), and
   copy-on-write on the 80386. These are not decided.
