# Mouse driver details

This page tells how `MOUSE.COM` operates. For the use of the driver,
refer to [Mouse driver](index.md).

## Build

    BIN=/path/to/clang-retro/bin SYSROOT=/path/to/i8086-msdos \
    OUT=out sh mouse/build.sh

The script makes `out/MOUSE.COM` with the tiny memory model. With
`MTEST=1`, it also makes the test program `out/MTEST.COM`.
`scripts/build-sysroot.sh` puts `MOUSE.COM` in `$SYSROOT/bin`.

## Source files

| File | Contents |
| --- | --- |
| `mouse/main.c` | The command line, the device probes, the interrupt hooks and the unload |
| `mouse/int33.c` | The INT 33h functions and the event handlers |
| `mouse/pointer.c` | The position, the limits, the counters and the speed (no hardware) |
| `mouse/cursor.c` | The video modes, the cursor and the INT 10h hook |
| `mouse/decode.c` | The packet decoders of all protocols (no hardware) |
| `mouse/touchpad.c` | The touchpad gestures (no hardware) |
| `mouse/ps2.c` | The PS/2 device class |
| `mouse/serial.c` | The serial device class |
| `mouse/bus.c` | The bus mouse device class |
| `mouse/entry.S` | The interrupt entries and the stack change |

The files that touch no hardware also compile on the host, for the host
tests.

## Design

The driver has three layers:

1. **Device classes.** Each class (`ps2.c`, `serial.c`, `bus.c`) has a
   probe, a service function for its IRQ and a stop function. The probe
   fills `struct device` with the functions of the class. The rest of
   the driver calls the device only through `struct device`.
2. **Decoders.** Each protocol is a `struct proto`: a table of sync
   patterns, a decode function and an optional function for an extra
   byte. One framer (`decoder_feed`) finds the packets for all
   protocols. A touchpad protocol gives each sample to the gesture
   engine (`touchpad.c`), which makes relative motion.
3. **The INT 33h state.** `deliver()` gives each report to the pointer
   state (`pointer.c`). This moves the position, counts the button
   events, moves the cursor and queues the events for the handlers.

### Interrupt entries

`entry.S` has four entries: INT 33h, the mouse IRQ, IRQ 0 (the timer)
and INT 10h. Each entry:

1. Pushes the registers of the caller on the caller's stack.
2. Moves to the driver stack (1536 bytes). If the caller already uses
   the driver stack, the entry stays on it.
3. Calls the C function with interrupts off. The C code never sets the
   interrupt flag.
4. Calls the event handlers that have events, with interrupts on.
5. Goes back to the caller's stack and restores the registers.

The C code finds the saved registers through `frame_ss:frame_sp`
(`struct frame`).

An event handler runs on the driver stack. While it runs, `stack_top`
is the lowest point of the driver stack that is in use. An IRQ that
interrupts the handler, or an INT 33h call from the handler, uses the
stack below that point. An IRQ during a handler does not call the
handler again. Its events wait until the handler returns.

The timer entry calls the BIOS timer handler first, which sends the end
of interrupt. Then the driver measures the speed for the double-speed
threshold and ends the touchpad taps.

The INT 10h entry removes the cursor before a BIOS call that writes or
reads the screen (functions 00h, 05h to 0Ah, 0Ch to 0Eh, 11h, 13h and
4Fh). It draws the cursor again after the call. After a mode change it
reads the new video mode. When the cursor is not on the screen, the
entry goes to the BIOS at once.

### Cursor

The text cursor changes one cell: `(cell AND screen mask) XOR cursor
mask`. The defaults are 77FFh and 7700h.

The graphics cursor uses one engine for all modes. A `struct gfx` gives
the layout of each mode:

| Modes | Bits for each pixel | Planes | Memory |
| --- | --- | --- | --- |
| 04h, 05h | 2 | 1 | B800h, odd lines at 2000h |
| 06h | 1 | 1 | B800h, odd lines at 2000h |
| 0Dh, 0Eh, 0Fh, 10h, 11h, 12h | 1 | 4 | A000h, planar |
| 13h | 8 | 1 | A000h |

For each of the 16 cursor rows, the engine makes the screen mask and
the cursor mask as memory bytes. Then it changes each memory byte with
one read and one write: `new = (old AND keep) XOR flip`. It keeps the
old bytes in a buffer of 256 bytes, and writes them back to remove the
cursor.

In the planar modes, the engine selects one plane at a time. It reads
and keeps the graphics controller registers on a VGA. On an EGA, which
cannot read them, it writes the BIOS values after the draw.

### Virtual screen

| Mode | Virtual size | Granularity of X, Y |
| --- | --- | --- |
| 80-column text | columns × 8 by rows × 8 | 8, 8 |
| 40-column text | columns × 16 by rows × 8 | 16, 8 |
| 320-pixel graphics modes | 640 by the height | 2, 1 |
| Other graphics modes | width by height | 1, 1 |

The driver reads the number of text rows from the BIOS (0040:0084h), so
43-line and 50-line modes operate.

## INT 33h functions

| AX | Function |
| --- | --- |
| 00h | Reset and get the status: `AX = FFFFh`, `BX` = buttons |
| 01h, 02h | Show and hide the cursor |
| 03h | Get the position and the buttons; `BH` = wheel steps after function 11h |
| 04h | Set the position |
| 05h, 06h | Get the press and release counts; `BX = FFFFh` gives the wheel after function 11h |
| 07h, 08h | Set the X and Y limits |
| 09h | Set the graphics cursor |
| 0Ah | Set the text cursor |
| 0Bh | Get the motion counters |
| 0Ch | Set the event handler |
| 0Fh | Set the mickeys for 8 pixels |
| 10h | Set the exclusion area |
| 11h | Wheel API: `AX = 574Dh`, `CX` bit 0 = wheel |
| 13h | Set the double-speed threshold |
| 14h | Swap the event handlers |
| 15h, 16h, 17h | Get the state size, save the state, restore the state |
| 18h, 19h | Set and get an alternate event handler (3 handlers) |
| 1Ah, 1Bh | Set and get the sensitivity |
| 1Dh, 1Eh | Set and get the display page |
| 1Fh, 20h | Disable and enable the driver |
| 21h | Software reset |
| 22h, 23h | Set and get the language (English only) |
| 24h | Get the version (8.20), the device type and the IRQ |
| 25h | Get the general information |
| 26h | Get the largest virtual coordinates |
| 27h | Get the text masks and the motion counters |
| 2Ah | Get the cursor level |
| 31h | Get the limits |
| 32h | Get the functions from 25h that the driver has |
| 4Dh | Get the copyright text |
| 6Dh | Get the version bytes |
| 4352h | This driver only: installation check (`AX = 5243h`, `BX` = segment) |
| 4355h | This driver only: unload (`AX = 0`, or 1 when a vector moved) |

The event handler gets `AX` = events, `BX` = buttons (and the wheel
steps in `BH`), `CX`, `DX` = position, `SI`, `DI` = motion counters.
`DS` is the data segment of the driver.

The device types of function 24h are 1 (Logitech bus), 2 (serial), 3
(InPort) and 4 (PS/2).

## Protocols

### Serial

All serial mice operate at 1200 baud.

| Protocol | Line | Packet |
| --- | --- | --- |
| Microsoft | 7N1 | `01LRYYXX 00XXXXXX 00YYYYYY` |
| Logitech | 7N1 | Microsoft, then `00M00000` when the middle button is down or goes up |
| Microsoft wheel | 7N1 | Microsoft, then `00?MZZZZ` (Z: wheel, 4-bit signed) |
| Microsoft 3-button | 7N1 | Microsoft; a packet with no motion and no change toggles the middle button |
| Mouse Systems | 8N1 | `10000LMR X1 Y1 X2 Y2` (buttons 0 when down, +Y is up) |
| Sun | 8N1 | `10000LMR X Y` |
| MM Series | 8O1 | `100SsLMR 0XXXXXXX 0YYYYYYY` (S: X is positive; s: Y is up) |

The probe drops DTR and RTS for 3 timer ticks, then raises them and
reads for 5 ticks. A Microsoft mouse sends `M`. A Logitech mouse sends
`M3`. A wheel mouse sends `MZ`. A Plug and Play ID can follow.

### PS/2

| Protocol | Packet |
| --- | --- |
| PS/2 | `YyXx1MRL X Y` (X, Y: 9-bit signed with the sign bits x, y; +Y is up) |
| IntelliMouse | PS/2, then the wheel (8-bit signed) |
| IntelliMouse Explorer | PS/2, then `00BAZZZZ` (buttons 5 and 4, wheel 4-bit signed) |

The probe resets the device (command FFh) and waits for AAh. Then:

1. It tries a Synaptics touchpad: the "identify" query (four `E8h`
   commands with the argument 00h, then `E9h`). The second byte is 47h
   on a Synaptics pad.
2. It tries an ALPS touchpad: three `E6h` commands and `E9h`, then three
   `E7h` commands and `E9h`. The second report identifies the model.
3. Otherwise it resets the device again and sends the sample rates 200,
   100, 80. The ID 3 is an IntelliMouse. Then it sends 200, 200, 80. The
   ID 4 is an IntelliMouse Explorer.
4. It sets 100 samples each second, 8 counts for each millimeter and
   scaling 1:1, and enables the data.

During the probe the keyboard is off (command ADh), so the keyboard IRQ
cannot take the bytes of the mouse.

### Synaptics touchpad

The driver sets the mode byte C1h (absolute, 80 packets each second, W
mode) with four `E8h` commands and "set sample rate 20". Pads without
the extended capabilities get C0h (no W mode).

| Byte | Bits |
| --- | --- |
| 1 | `1 0 W3 W2 0 W1 R L` |
| 2 | `Y11..Y8 X11..X8` |
| 3 | `Z` (pressure) |
| 4 | `1 1 Y12 X12 0 W0 R L` |
| 5 | `X7..X0` |
| 6 | `Y7..Y0` |

W 0 is two fingers, W 1 is three fingers, W 3 is a packet from a
pass-through device (a pointing stick in bytes 2, 5 and 6), and W 4 to
15 is the width of one finger. The middle button is `(byte 1 XOR byte 4)
AND 1`.

### ALPS touchpad, version 2

Four "disable" commands and then "enable" put the pad in absolute mode.

| Byte | Bits |
| --- | --- |
| 1 | `1 1 1 1 1 ? ? ?` |
| 2 | `X6..X0` |
| 3 | `0 X9..X7 ? ? F G` (F: finger, G: gesture) |
| 4 | `0 Y9..Y7 0 M R L` |
| 5 | `Y6..Y0` |
| 6 | `Z` (127: motion of the pointing stick) |

A packet that starts `xx001xxx` is a 3-byte PS/2 packet of the pointing
stick. The pad reports a tap that it finds itself as G with no F. The
driver gives this a pressure, so the gesture engine sees a short touch.

### Bus mice

| Card | Registers |
| --- | --- |
| InPort | Address register at base, data at base + 1, ID at base + 2 (DEh). Register 0: buttons; 1: X; 2: Y; 7: mode. |
| Logitech | Data at base, signature at base + 1, control at base + 2, configuration at base + 3. Four nibble reads give X and Y; the last nibble read also gives the buttons. |

Both cards make an IRQ 30 times each second. The probe finds the IRQ:
it turns the card interrupts on and off and reads the interrupt request
register of the interrupt controller.

## Touchpad gestures

| Setting | Synaptics | ALPS |
| --- | --- | --- |
| Pad area (X) | 1472 to 5472 | 0 to 1023 |
| Mickeys for each pad unit | 1/6 | 2/3 |
| Pressure that starts a touch | 30 | 25 |
| Pressure that ends a touch | 25 | 20 |
| Edge scroll zone | the right 1/12 of the pad | the right 1/12 of the pad |
| One wheel step | 1/20 of the pad height | 1/20 of the pad height |

A tap is a touch of 20 packets or fewer that moves less than 1/40 of the
pad width. A tap holds its button down for 3 timer ticks. A touch in
that time starts a drag.

## Measurements

### Size

| Item | Bytes |
| --- | --- |
| `MOUSE.COM` file | about 21 600 |
| Memory in use after load | about 24 800 |

The driver keeps all its code in memory, also the probes and the
command line. The PS/2, serial and bus classes are all in the file. It
gives its environment block back to DOS. Use `LOADHIGH` (`LH`) to load
it into upper memory.

### Speed

`MTEST BENCH` measures one cursor move (remove and draw) with the
default arrow. The values are from QEMU, where each access to the VGA
registers and to EGA, VGA and CGA video memory is slow, as on real
hardware.

| Mode | Each pixel (first version) | Each byte (this version) |
| --- | --- | --- |
| 12h (VGA planar) | 439 µs | 109 µs |
| 04h (CGA) | 219 µs | 27 µs |
| 13h (MCGA) | less than 1 µs | less than 1 µs |

In the planar modes, the first version read and wrote each pixel
through the graphics controller: about 4600 port and memory accesses for
each draw. This version uses about 400.

The host benchmark (`BENCH=1 sh tests/mouse/run-host-tests.sh`) decodes
random packets in each protocol. All decoders take 2 to 4 ns for each
byte on a current x86-64 computer. On a PC, a decoder runs once for each
byte of the mouse: 120 to 400 bytes each second.

## Tests

| Test | What it does |
| --- | --- |
| `tests/mouse/run-host-tests.sh` | Encodes 20 000 random reports in each of 9 protocols, decodes them and compares. Tests the sync of the framer, the touchpad gestures, the bus decoders and the pointer state. |
| `tests/mouse/qemu-mouse.sh` | Starts FreeDOS 1.3 in QEMU, loads `MOUSE.COM` and runs `MTEST.COM`. The script sends motion, buttons and the wheel through the QEMU monitor. |

`qemu-mouse.sh` has these tests:

| Test | Mouse |
| --- | --- |
| `ps2` | The QEMU PS/2 mouse, found as an IntelliMouse Explorer |
| `ps2std` | The same mouse with `/M:PS2` (3-byte packets) |
| `imps2` | The same mouse with `/M:IMPS2` |
| `serial` | The QEMU serial mouse on COM1, found as a Logitech mouse |
| `bench` | `MTEST BENCH` |

`MTEST API` tests the functions that need no motion, and the cursor in
modes 03h, 04h, 06h, 12h and 13h. It also writes a character under the
cursor with INT 10h and checks that the INT 10h hook keeps the screen
correct. `MTEST EVENTS` checks the motion in four directions, the three
buttons, the wheel and the event handler.

The emulators do not have a touchpad or a bus mouse. The host tests
test those decoders with packets made from the protocol tables above.
