# ndtermx

**The whole Tandberg TDV 2200 on your desktop.** ndtermx opens a window of its own and draws the screen dot
by dot, in the character shapes from the terminal's own memory chip, with the graphics board and the
Norwegian keyboard.

[Download](https://github.com/RetroCoreLabs/ndtermx/releases/latest) · [Get started](getting-started.md)

**A recorded session with SINTRAN III's configuration program**: its menu, then four of its pages.

![ndtermx playing back a recorded session with SINTRAN III's configuration program: its menu, then the pages BACKGROUND, IO-COMM, LAMU and SCSI.](images/readme/demo.gif)

## Why ndtermx

- **It looks right.** The letters are the terminal's own, and a dot has the true shape, so a circle
  drawn by the host is round.
- **It shows graphics.** NOTIS-BG draws its charts on the graphics board, as it did in the office.
- **You need not learn the keys first.** The Tandberg keyboard is there to click on, and each key lights
  up when you press it on the PC.
- **It is one file.** The window library and the fonts are built in.

It runs on Windows, Linux, macOS, FreeBSD, NetBSD and OpenBSD, in any desktop. It is built with SDL 2.

## Learn it in five steps

1. Start `ndtermx`. The **Hosts** page opens. Choose **Add a host**, fill it in and connect.
2. Press **Esc** to wake SINTRAN and log in.
3. Press **Shift+F11**. The keyboard comes up. Find HJELP and SLUTT, and click them.
4. Press **F11** for the full screen, and again to come back.
5. Press **F12**, then Config, then Colours, and choose the screen you remember.

## The keyboard on screen

**ndtermx with the drawn keyboard.** Click a key to press it. The lamps on it are those the host lights.

![ndtermx with the drawn TDV 2200 keyboard under the screen: the configuration menu of SINTRAN III above, every key of the terminal below.](images/readme/ndtermx.png)

Shift+F11 shows and hides it. The letters on the keys follow the keyboard language.

## Graphics

**NOTIS-BG drawing on the graphics board**: a form is filled in, then a bar chart and a pie chart come up.

![The graphics board in ndtermx: a NOTIS-BG form, then a bar chart and a pie chart being drawn.](images/readme/charts.gif)

- **The TDV 2200 graphics board**, 720 by 336 dots, drawn over the text.
- **Tektronix 4014 pictures** as a VT100.
- **Plot files** with no host: `ndtermx --plot FILE.plt`. Add `--baud 9600` to watch the picture come at the
  speed of an old line.
- **The light pen is the mouse.** When a program waits for the pen, or for a point on the 4014, click on the screen.

## The screen

| What | How |
|---|---|
| Any size | Drag the window. The picture keeps its shape |
| Full screen | F11; the status line is hidden there |
| The original letters | Screen font: ROM, 8 by 14 dots |
| Smooth letters | Screen font: TrueType (DejaVu Sans Mono, built in), or your own with `--font FILE.ttf` |
| Copy text | Drag over it with the mouse. It is copied when you let go |

**Twelve sets of colours**, and your own two under Own colours.

![The Colours page of the ndtermx menu: RetroTerm, Amber, Blue, Clay, Cyan, Green, Green Phosphor, Paper White, Pine, Plum, Slate, White and Own colours.](images/guides/ndtermx-colours.png)

## Connecting

```bash
ndtermx nd100 23                      # telnet
ndtermx --ssh user@host               # SSH
ndtermx --serial COM3 9600            # a serial line (/dev/ttyUSB0 on Linux)
ndtermx -m vt100 --exec               # your own shell, as a VT100 (not on Windows)
ndtermx -m vt100 --plot sin.plt       # a Tektronix plot, no connection
ndtermx --font truetype nd100 23      # smooth letters
```

- **Telnet** tells the host the terminal type and the size of the screen.
- **SSH** checks the host's key against `known_hosts` and asks before it takes a new one. It tries the SSH
  agent, then your keys without a pass phrase, then asks for the password in a box.
- **Serial** starts at 9600 baud, 8N1. `--serial /dev/ttyS3,9600,7E1` gives another frame.

Every option is in [the table on the ndterm page](ndterm.md#all-options); both programs take the same ones.

## The menu

F12 opens it. Up, Down and Return choose, Esc goes back one page, F12 closes it.

**The Config page of ndtermx's menu.**

![The Config page of the ndtermx menu: emulation, keyboard language, local echo, what Enter sends, PUSH keys, ALT keys, colours, screen font, show keyboard, status bar, screen saver and data log.](images/guides/ndtermx-config.png)

| Page | What is there |
|---|---|
| Disconnect | Closes the line; shown only while connected |
| Hosts | Add a host, connect once without saving, and up to 16 saved hosts, each with its own terminal type and keyboard language |
| Send | Any TDV key by name, a break, and the OPCOM tool |
| Screen | Clear the screen; tests of the character pages and of the light pen |
| Information | Address, terminal type, time connected, bytes in and out, keys pressed |
| Config | The settings below |
| Quit | The same as Ctrl+F12 |

| Config row | What it does |
|---|---|
| Emulation | TDV 2200 or VT100 |
| Keyboard language | Which national letters the terminal has; 12 to choose from |
| Local echo | Shows what you type, for a host that does not send it back |
| Enter sends | CR, LF, or both |
| PUSH keys | What P1 to P16 send: 12, 32 or 48 bytes each. The host can load them too |
| ALT keys | Which TDV key each Alt key presses |
| Colours | The twelve sets and your own |
| Screen font | ROM or TrueType |
| Show keyboard | The same as Shift+F11 |
| Status bar | The lines at the bottom, on or off |
| Data log | Writes every byte in and out to a file, with the time |

The rows for the screen saver change nothing in ndtermx: only the RP2350pc board draws the screen savers.

## The keys

| Press | To get |
|---|---|
| F12, Ctrl+F12 | The menu, quit |
| F11, Shift+F11 | Full screen, the keyboard on screen |
| Alt+H, F9 | HJELP |
| Alt+X, End | SLUTT |
| Alt+A, Alt+S | ANGRE, STRYK |
| Alt+K, Alt+Y | KOPI, FLYTT |
| Alt+U, F10 | FUNK |
| F1 to F8 | PUSH P1 to P8 |

The rest is in [the PC keyboard map](../c/docs/pc-keymap.md).

## The OPCOM tool

**The Debug page of the OPCOM tool**, before anything has been read from the machine.

![The OPCOM tool in ndtermx: a list of pages on the left (Debug, Registers, Scratch, Int read, Int write, Memory, Code, IOX, Boot, Files, Console, Log) and the registers of the processor on the right.](images/guides/ndtermx-opcom.png)

F12, Send, **OPCOM tool** works on the console of an ND-100 whose processor is stopped: registers, memory,
instructions, single steps, a breakpoint, starting the machine, and loading program files.
[Its own page](../c/docs/opcom-tool.md) has every key, and a list of what has not yet been tried on a real machine.

## For tests and scripts

| Option | What it gives |
|---|---|
| `--shot FILE.ppm` | One picture of the screen, then the program ends |
| `--feed FILE` | A file's bytes shown as if a host had sent them |
| `--keylog FILE` | Each key you press and the bytes it sent |
| `--mcp PORT` | A server on this machine only (127.0.0.1) that speaks the Model Context Protocol: connect, send, press keys, use the mouse, read the screen, take a picture |

## Settings

| System | File |
|---|---|
| Linux, macOS, the BSDs | `~/.config/ndtermx/ndtermx.ini`, or under `$XDG_CONFIG_HOME` |
| Windows | `%APPDATA%\ndtermx\ndtermx.ini` |

The menu saves them, and the file can be edited by hand. The data log is `ndtermx-data.log` in the same folder.

## What it does not do

- No paste from the clipboard.
- No list of earlier lines.
- What the host prints on the terminal's printer is not saved.
- No Kermit; that is on the RP2350pc board.

## Building

ndtermx needs SDL 2 and the git submodule `external/SDL_ttf` (with its FreeType):

```bash
git submodule update --init --recursive
cmake -S c -B c/build -DCMAKE_BUILD_TYPE=Release
cmake --build c/build --target ndtermx
```

What each system needs first: [Prerequisites](../README.md#prerequisites).
