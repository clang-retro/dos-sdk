# Console and full-screen libraries

The C library of the DOS sysroot has `<conio.h>`, the text-mode console
of Turbo C and Microsoft C. `<dos.h>` and `<i86.h>` also have `int86`,
`intdos`, `union REGS`, `delay`, `sound`, `inportb` and the other helpers
that full-screen programs use.

The graphics and text-mode libraries are in
[clang-retro/consoleui](https://github.com/clang-retro/consoleui). The
DOS sysroot of the toolchain package has them:

| Header | Library | What it is |
| --- | --- | --- |
| `<graphics.h>` | `-lgraph` | The Borland Graphics Interface (BGI) functions of Turbo C and Borland C++ |
| `<graph.h>` | `-lgraph` | The graphics and text functions of Microsoft C 6.0 |
| `<fastgraf.h>` | `-lgraph` | The `fg_` functions of the Fastgraph library |
| `<curses.h>`, `<panel.h>` | `-lcurses` | PDCurses 3.9 |
| `<cwin.h>` | `-lcwin` | Character Windows (CW, also named Character Oriented Windows or COW), the window system of the character-mode Microsoft applications |
| `<tui.h>` | `-ltui` | A C++ text-mode window toolkit |
| `<cxlwin.h>`, `<tcxl.h>`, ... | `-lcxl` | The CXL 5.2 and TCXL 5.5 text-mode libraries |
| `<tvision/tv.h>` | `-ltvision` | Borland's Turbo Vision 2.0 |

Refer to the [consoleui documentation](https://clang-retro.github.io/consoleui/).

## conio.h

The console functions write straight to text-mode video memory and keep
the BIOS cursor in step:

- Windows and the cursor: `window`, `clrscr`, `clreol`, `insline`,
  `delline`, `gotoxy`, `wherex`, `wherey`, `_setcursortype`. Coordinates
  start at 1 and are inside the current window.
- Colors: `textcolor`, `textbackground`, `textattr`, `highvideo`,
  `lowvideo`, `normvideo`, with the `COLORS` names (`BLACK` to `WHITE`)
  and `BLINK`.
- Output: `putch`, `cputs`, `cprintf`, `vcprintf`. Text wraps at the
  window's edge and scrolls the window (`_wscroll = 0` stops scrolling).
- Input: `getch`, `getche`, `kbhit`, `ungetch`, `cgets`, `cscanf`,
  `getpass`. Extended keys arrive as 0 followed by the scan code.
- Screen contents: `gettext`, `puttext`, `movetext`, and `textmode` and
  `gettextinfo` (`C80`, `BW80`, `C40`, `MONO`, `C4350` for 43 or 50
  lines).
- Ports: `inp`, `inpw`, `outp`, `outpw`.
