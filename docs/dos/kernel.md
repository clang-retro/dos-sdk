# Process kernel

The process kernel is a resident program for 16-bit DOS. When it is
complete, it will give DOS programs `fork`, `waitpid`, pipes and signals
between processes, and it will run processes at the same time on the
timer interrupt.

This version is the third step. It gives `fork`, `_exit`, `waitpid` and
`sched_yield`, and it switches processes on the timer interrupt. Without
the kernel, `fork` fails with `ENOSYS`.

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

A session starts when a program calls `fork` the first time. That program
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
- The process ID, the parent and the exit status.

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
- It calls `sched_yield`, `sleep`, `nanosleep` or a thread wait.
- It ends.
- Its time slice ends, and the code that the timer interrupted can stop.

The kernel stops the interrupted code only when all these conditions are
true:

- The code is in the memory of the process. The kernel does not stop
  DOS, the BIOS, a device driver or another resident program.
- DOS is not busy: the InDOS flag and the critical error flag are 0.
- The kernel itself does not run.

Thus a process that waits for a key in DOS or in the BIOS keeps the
processor until the key comes. The other processes wait. A later version
can switch in these waits.

The kernel does not keep the state of a math coprocessor for each
process. The 16-bit C library does not use the coprocessor.

The C library calls the kernel. A program uses the usual POSIX calls:
`fork`, `waitpid`, `wait`, `_exit`, `exit`, `getpid`, `getppid` and
`sched_yield`.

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

On an error, the kernel sets the carry flag and puts the error code in
AX:

| AX | Name | Cause |
| --- | --- | --- |
| 1 | `KERNEL_EBUSY` | Unload: another program hooked an interrupt after the kernel |
| 2 | `KERNEL_ENOXMS` | Fork: no XMS driver |
| 3 | `KERNEL_ENOMEM` | Fork: not sufficient XMS memory |
| 4 | `KERNEL_EAGAIN` | Fork: the process table is full. Unload: processes run |
| 5 | `KERNEL_ECHILD` | Wait: no child matches |
| 6 | `KERNEL_EINVAL` | The function is not known |

The interface version is 0.3. Version 0.3 has the same functions as
version 0.2, and adds the switches on the timer. Version 0.1 had
functions 00h to 02h only.

If no kernel is resident, the install check returns AL = 00h, or a value
other than FFh in AL with BX not equal to 4352h.

## Build and test

The toolchain package has the four files in `i8086-msdos/bin`.
`kernel/build.sh` builds them with the 16-bit DOS sysroot:

    BIN=/path/to/bin SYSROOT=/path/to/i8086-msdos OUT=kernel-bin sh kernel/build.sh

`tests/run-kernel-tests.sh` builds the kernel and the test programs, and
runs them in DOSBox. `tests/kernel/fork.c` tests the processes in each
memory model, and `tests/kernel/preempt.c` tests the switches on the
timer. emu2 does not keep a program resident (INT 21h
31h), so the test does not run in emu2.

## Plan

Done:

1. `fork`, `_exit` and `waitpid`. Processes switch only when they wait.
2. Switches on the timer interrupt, only when DOS and the BIOS are not
   busy.

The next steps are these:

1. Pipes, inherited file handles and signals between processes.
2. `exec` and `posix_spawn` in a child process.
3. The same interface in the 32-bit runtime.
4. Switches while a process waits for a key in DOS (INT 28h).
5. Processes on the 8088 without XMS (EMS or a swap file), and
   copy-on-write on the 80386. These are not decided.
