# ndtermx

ndtermx is the TDV 2200 terminal in a window of its own (SDL 2), drawn dot for dot in the
terminal's ROM font, with the TDV keyboard drawn under the screen when you want it and the
graphics board's pictures on top of the text.

![ndtermx playing back a recorded session with SINTRAN III's configuration program: its menu, then the pages BACKGROUND, IO-COMM, LAMU and SCSI.](images/readme/demo.gif)

![The graphics board: a NOTIS-BG form, then a bar chart and a pie chart being drawn.](images/readme/charts.gif)

![ndtermx with the drawn TDV 2200 keyboard under the screen (Shift+F11).](images/readme/ndtermx.png)

## Starting it

The command line is the same as ndterm's; see [ndterm](ndterm.md#starting-it).

```bash
ndtermx nd100 23                      # telnet
ndtermx --ssh user@host               # SSH
ndtermx -m vt100 --plot sin.plt       # show a Tektronix plot, no connection
ndtermx --font truetype nd100 23      # a smooth TrueType font in place of the ROM font
```

## What it has beyond ndterm

- **The ROM font**, or a TrueType font for smooth text at any window size (`--font`, or the
  Screen font row of the menu).
- **The drawn TDV keyboard** under the screen (Shift+F11, or the menu).
- **Colours**: a choice of screen colour sets in the menu, and your own.
- **Graphics**: the TDV 2200 graphics board (US from the host, or `--plot`) and the VT100's
  Tektronix 4014 picture, drawn over the text.
- **The light pen as a mouse click**: while the graphics board waits for a light pen hit, a
  click on the screen is the hit; on the VT100's 4014 a click is the graphic input pick.
- **Pictures for tests**: `--shot FILE.ppm` writes the screen as ndtermx draws it and ends;
  the MCP server (`--mcp PORT`) also takes screenshots of the open window.

## The menu

F12 opens the same menu as in ndterm, with the rows that only a window has: screen font, drawn
keyboard, colours and status bar.

## The keys

The same as ndterm: the TDV keys with Alt, the PUSH keys on F1 to F8;
[the PC keyboard map](../c/docs/pc-keymap.md) has them all.

## Settings

`$XDG_CONFIG_HOME/ndtermx/ndtermx.ini`, `~/.config/ndtermx/ndtermx.ini`, or on Windows
`%APPDATA%\ndtermx\ndtermx.ini`.

## Building

ndtermx needs SDL 2 and the git submodule `external/SDL_ttf` (with its FreeType), which the
build compiles into the program:

```bash
git submodule update --init --recursive
cmake -S c -B c/build -DCMAKE_BUILD_TYPE=Release
cmake --build c/build --target ndtermx
```
