# Process kernel

The process kernel is a resident program for 16-bit DOS. When it is
complete, it will give DOS programs `fork`, `waitpid`, pipes and signals
between processes, and it will run processes at the same time on the
timer interrupt.

This version is the first step. The kernel loads, answers the install
check, counts the timer interrupts and unloads. It does not run
processes yet: without the kernel, and with this version, `fork` fails
with `ENOSYS`.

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
after the kernel. Unload that program first.

## Interface

A program calls the kernel with INT 2Fh: AH = CBh, AL = the function.
`kernel/kernel.h` has the constants.

| AL | Function | Return values |
| --- | --- | --- |
| 00h | Install check | AL = FFh, BX = 4352h ("CR"), CX = the CPU class of the image (86, 286 or 386), DX = the interface version (DH major, DL minor) |
| 01h | Status | AX = 0, CX:BX = the timer ticks since the kernel loaded, DX = the PSP segment of the kernel |
| 02h | Unload | AX = 0 if the kernel unloaded, or 1 if another program hooked one of its interrupts |

An unknown function returns AX = FFFFh.

If no kernel is resident, the install check returns AL = 00h, or a value
other than FFh in AL with BX not equal to 4352h.

## Build and test

The toolchain package has the four files in `i8086-msdos/bin`.
`kernel/build.sh` builds them with the 16-bit DOS sysroot:

    BIN=/path/to/bin SYSROOT=/path/to/i8086-msdos OUT=kernel-bin sh kernel/build.sh

`tests/run-kernel-tests.sh` builds the kernel and a test program, and
runs them in DOSBox. emu2 does not keep a program resident (INT 21h
31h), so the test does not run in emu2.

## Plan

The next steps are these:

1. `fork`, `_exit` and `waitpid`. Processes switch only when they wait.
2. Switches on the timer interrupt, only when DOS and the BIOS are not
   busy.
3. Pipes, inherited file handles and signals between processes.
4. `exec` and `posix_spawn` in a child process.
5. The same interface in the 32-bit runtime.
