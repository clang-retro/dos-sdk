# Mouse driver

`MOUSE.COM` is a mouse driver for DOS. It gives programs the standard
mouse interface, INT 33h. Programs that use a Microsoft or CuteMouse
driver operate with it and need no changes. This includes the
consoleui libraries, softgfx and the programs that you compile with the
SDK.

The driver is in the sysroot, in `i8086-msdos/bin/MOUSE.COM`. It
operates on all PCs from the 8088 up. You can redistribute it.

## Load the driver

Type `MOUSE` at the DOS prompt, or put it in `AUTOEXEC.BAT`:

    MOUSE

The driver finds the mouse and stays in memory. It tells you the type
of mouse that it found:

    Mouse driver installed: IntelliMouse Explorer, IRQ 12.

To remove the driver from memory, type `MOUSE /U`.

## Supported mice

| Connection | Mice |
| --- | --- |
| PS/2 port | Standard PS/2 mice with 2 or 3 buttons |
| PS/2 port | IntelliMouse and compatible mice with a wheel |
| PS/2 port | IntelliMouse Explorer and compatible mice with a wheel and 5 buttons |
| PS/2 port | Synaptics touchpads |
| PS/2 port | ALPS touchpads (protocol version 2) |
| PS/2 port | Other touchpads and pointing sticks, as a standard PS/2 mouse |
| Serial port | Microsoft mice with 2 buttons |
| Serial port | Logitech mice with 3 buttons |
| Serial port | Microsoft IntelliMouse with a wheel |
| Serial port | Mouse Systems mice (use `/M:MSYS`) |
| Serial port | Sun mice (use `/M:SUN`) |
| Serial port | MM Series mice (use `/M:MM`) |
| Serial port | Microsoft mice that send the middle button as an empty packet (use `/M:MS3`) |
| Bus card | Microsoft InPort bus mice |
| Bus card | Logitech bus mice |

USB mice operate when the BIOS has USB legacy support. The BIOS then
shows the USB mouse as a PS/2 mouse.

The driver tries the PS/2 port first, then the serial ports COM1 to
COM4, then a bus mouse card. Mouse Systems, Sun and MM Series mice do
not send an ID, so the driver cannot find them. Give their protocol
with `/M`.

## Touchpads

The driver puts Synaptics and ALPS touchpads in absolute mode. Then it
gives these gestures:

| Gesture | Result |
| --- | --- |
| Move one finger | Move the pointer |
| Tap with one finger | Click the left button |
| Tap with two fingers | Click the right button (Synaptics) |
| Tap with three fingers | Click the middle button (Synaptics) |
| Tap, then touch again and move | Drag with the left button |
| Tap two times | Double-click |
| Move one finger down the right edge | Turn the wheel |
| Move two fingers up or down | Turn the wheel (Synaptics) |

The physical buttons of the touchpad also operate. A pointing stick on
the same port operates as a mouse.

Use `/T:` to select the gestures. For example, `/T:TE` gives taps and
edge scroll, but not two-finger scroll. Use `/T-` to use the touchpad as
a standard PS/2 mouse.

## Options

| Option | Function |
| --- | --- |
| `/P` | Use only a PS/2 mouse or touchpad |
| `/S` | Use only a serial mouse. `/S1` to `/S4` select the port. |
| `/B` | Use only a bus mouse |
| `/M:protocol` | Use this protocol: `MS`, `MS3`, `LOGI`, `WHEEL`, `MSYS`, `SUN`, `MM`, `PS2`, `IMPS2` or `IMEX` |
| `/I:irq` | Use this IRQ for a serial or bus mouse |
| `/A:port` | Use this port for a bus mouse card, in hexadecimal, for example `/A:238` |
| `/W-` | Do not enable the wheel |
| `/T-` | Use a touchpad as a standard PS/2 mouse |
| `/T:gestures` | Select the touchpad gestures: `T` tap, `E` edge scroll, `S` two-finger scroll |
| `/V` | Show what the driver finds |
| `/U` | Remove the driver from memory |
| `/?` | Show the options |

## For programmers

Call INT 33h as you do for other mouse drivers. The driver has the
functions of the Microsoft driver, version 8, and the wheel functions of
CuteMouse:

1. Call function 11h. The driver returns `AX = 574Dh`. Bit 0 of `CX` is
   1 when the mouse has a wheel.
2. Then function 03h returns the wheel steps since the last call in
   `BH`. A positive value is a turn toward the user.
3. The event handler of function 0Ch gets event bit 80h for the wheel,
   with the steps in `BH`.

Refer to [Mouse driver details](details.md) for the list of functions
and for the internal design.

## Limits

- The driver cannot find a Mouse Systems, Sun or MM Series mouse. Give
  the protocol with `/M`.
- The driver draws the cursor only in the standard text modes and in
  the CGA, EGA, VGA and MCGA graphics modes (modes 4 to 6 and 0Dh to
  13h). In SVGA and VESA modes, the program must draw its cursor. The
  position and the buttons operate in all modes.
- The hardware text cursor (function 0Ah, `BX = 1`) shows as the
  software text cursor.
- Touchpads other than Synaptics and ALPS version 2 (for example,
  Elantech) operate only as a standard PS/2 mouse. ALPS touchpads of
  versions 3 and later operate only as a standard PS/2 mouse.
- DOSBox has its own mouse driver and no PS/2 port for the mouse, so
  this driver finds no mouse there. Use the driver of DOSBox.
- The driver uses about 24 KB of memory. Load it with `LH` to put it in
  upper memory.
- Function 28h (set the video mode) and the acceleration curves
  (functions 2Bh to 2Eh) are not available.
