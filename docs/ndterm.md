# ndterm

**The Tandberg TDV 2200 inside the shell window you already have.** No desktop, no window of its own, no
installer: one program that turns Windows Terminal, xterm or the text console of a server into a
Norsk Data terminal.

[Download](https://github.com/RetroCoreLabs/ndtermx/releases/latest) · [Get started](getting-started.md)

**ndterm in a shell window**, showing the configuration menu of SINTRAN III. The two lines at the bottom
are ndterm's own: its status and its keys.

![ndterm in a shell window: the configuration menu of SINTRAN III, with the status line and the key bar at the bottom.](images/readme/ndterm.png)

## Why ndterm

- **It is where you already work.** Start it in a tab beside your other shells.
- **It works from far away.** Log in to a server with SSH, start ndterm there, and reach the old
  machine on the network behind it. Nothing but text goes over the line.
- **It knows the Norsk Data keys.** HJELP, SLUTT, ANGRE and the others are on Alt, the PUSH keys on
  F1 to F8. PED and NOTIS get the keys they ask for.
- **It has the right letters.** The terminal's own character sets are turned into Unicode, so Æ, Ø, Å
  and the line drawing look right in the font you already use.

## What it is, and what it is not

ndterm writes text: ANSI codes for colours and places, and UTF-8 for the characters. The shell window
draws the letters. That is why it runs nearly everywhere, and also why it **cannot show graphics**. For the
graphics board, plots and the keyboard on screen, use [ndtermx](ndtermx.md).

| Runs in | Notes |
|---|---|
| Windows 10 or later | Windows Terminal, and the Command Prompt and PowerShell windows. Not plain MS-DOS |
| Linux | Any terminal window that takes UTF-8, and SSH |
| macOS, FreeBSD, NetBSD, OpenBSD | The same; build it from source |

## Learn it in five steps

1. Type `ndterm`. The **Hosts** page opens. Choose **Add a host** and fill it in.
2. Connect, press **Esc** to wake SINTRAN, and log in.
3. Start PED or another full-screen program. Press **Alt+H** for HJELP and **Alt+X** for SLUTT.
4. Press **F12** and look through the menu. **Esc** goes back one page.
5. Next time type the address at once: `ndterm nd100 23`. Quit with **Ctrl+F12**.

## Connecting

```bash
ndterm nd100 23                       # telnet to host nd100, port 23
ndterm --ssh user@host -p 2222        # SSH
ndterm --serial /dev/ttyUSB0 19200    # a serial line at 19200 baud, 8N1
ndterm --serial /dev/ttyS3,9600,7E1   # a serial line with its frame
ndterm --serial COM3 9600             # the same on Windows
ndterm -m vt100 --exec vttest         # a program of this machine, as a VT100
ndterm                                # no address: the Hosts page opens
```

- **Telnet** tells the host the terminal type and the size of the screen. The normal port is 23.
- **SSH** checks the host's key against your `known_hosts`, and asks before it takes a new one. It tries
  the SSH agent, then the keys `id_ed25519`, `id_ecdsa` and `id_rsa` in `~/.ssh` that have no pass phrase,
  then asks for the password. The normal port is 22.
- **Serial** starts at 9600 baud, 8 bits, no parity, 1 stop bit.
- **A program of your own machine** with `--exec`, or your shell when no program is named. Not on Windows.

When the host closes the line, ndterm stays open, so you can connect again from the menu.

### All options

ndterm and ndtermx take the same command line:

| Option | What it does |
|---|---|
| `ADDRESS [PORT]` | Host to connect to; telnet unless one of the three below is given |
| `--telnet`, `--ssh`, `--serial` | The kind of the address. For a serial port the number after the device is its speed |
| `-p PORT` | The port, as `ssh -p` takes it |
| `-m tdv2200` or `-m vt100` | The terminal model |
| `-l LANGUAGE` | Keyboard language: `no dk sv de us fr sds fao en ch fi is`. Without it: the one in the settings, US ASCII at first |
| `--exec [PROGRAM ARGUMENTS]` | Run a program of this machine; with no program, your shell. Linux, macOS and the BSDs |
| `--feed FILE` | Feed a file's bytes into the terminal at start |
| `--plot FILE.plt [--baud N]` | Show a Tektronix plot file; with `--baud` at the speed of a line of N baud. Only ndtermx draws it |
| `--mcp PORT` | A server on 127.0.0.1:PORT that lets a script or a tool drive the terminal |
| `--font rom\|truetype\|FILE.ttf` | The screen font (ndtermx) |
| `--shot FILE.ppm` | Write one picture of the screen and end (ndtermx) |
| `--keylog FILE` | Write each key and the bytes it sent (ndtermx) |
| `--help`, `--version` | |

## The screen

- 80 columns by 25 rows as a TDV 2200, 24 rows as a VT100.
- Bold, low, italic, underline, blink, inverse, hidden and struck-out text, and 16, 256 or full
  colours, as far as the shell window shows them.
- Lines of double size, where the shell window knows them.
- A character that Unicode does not have is shown as `�`.
- **The status line** has the program, the terminal type, the address, the message lamps that the host
  has lit, and `tx` and `rx`, which light when bytes go out and come in. Below it is the key line. Turn
  both off under F12, Config, Status bar.

## The menu

F12 opens it. Up, Down and Return choose, Esc goes back one page, F12 closes it.

**The Config page of ndterm's menu**, over a SINTRAN screen.

![The Config page of the ndterm menu: emulation, keyboard language, local echo, what Enter sends, PUSH keys, ALT keys, status bar, screen saver and data log.](images/guides/ndterm-config.png)

| Page | What is there |
|---|---|
| Disconnect | Closes the line; shown only while connected |
| Hosts | Add a host, connect once without saving, and up to 16 saved hosts, each with its own terminal type and keyboard language |
| Send | Any TDV key by name, a break, and [the OPCOM tool](../c/docs/opcom-tool.md) |
| Screen | Clear the screen, and tests of the character pages |
| Information | Address, terminal type, time connected, bytes in and out, keys pressed |
| Config | The settings below |
| Quit | The same as Ctrl+F12 |

| Config row | What it does |
|---|---|
| Emulation | TDV 2200 or VT100 |
| Keyboard language | Which national letters the terminal has; 12 to choose from |
| Local echo | Shows what you type, for a host that does not send it back |
| Enter sends | CR, LF, or both |
| PUSH keys | What P1 to P16 send. P1 to P8 hold 12 bytes, P9 to P12 hold 32, P13 to P16 hold 48. The host can load them too |
| ALT keys | Which TDV key each Alt key presses |
| Status bar | The two lines at the bottom, on or off |
| Data log | Writes every byte in and out to a file, with the time |

The rows for the screen saver change nothing in ndterm: only the RP2350pc board draws the screen savers.

## The keys

| Press | To get |
|---|---|
| F12, Ctrl+F12 | The menu, quit |
| Alt+H, F9 | HJELP |
| Alt+X, End | SLUTT |
| Alt+A, Alt+S | ANGRE, STRYK |
| Alt+K, Alt+Y | KOPI, FLYTT |
| Alt+P, Alt+U | SKRIV, FUNK |
| Alt+M, Alt+F, Alt+V | MERK, FELT, AVSN |
| Alt+N, Alt+O, Alt+J | SETN, ORD, JUST |
| F1 to F8 | PUSH P1 to P8 |

The rest is in [the PC keyboard map](../c/docs/pc-keymap.md). Some shell windows keep Alt or function keys
for themselves. Then use F12, Send, or give the key another place under ALT keys.

## The OPCOM tool

F12, Send, **OPCOM tool** works on the console of an ND-100 whose processor is stopped: read and change
registers and memory, see the instructions, step, set a breakpoint, start the machine, and load a
program file into its memory. [Its own page](../c/docs/opcom-tool.md) has every key, and a list of what
has not yet been tried on a real machine.

## Driving it from a script

`--mcp PORT` starts a server on this machine only (127.0.0.1) that speaks the Model Context Protocol.
A tool can connect, send text, press keys, read the screen, and wait until a text appears.

## Settings

The menu saves them, and the file can be edited by hand:

| System | File |
|---|---|
| Linux, macOS, the BSDs | `~/.config/ndterm/ndterm.ini`, or under `$XDG_CONFIG_HOME` |
| Windows | `%APPDATA%\ndterm\ndterm.ini` |

`-m` and `-l` on the command line count for that run only. The data log is `ndterm-data.log` in the same folder.

## What it does not do

- No graphics, no plots, no keyboard on screen, no choice of colours or font: the shell window decides those.
- No list of earlier lines of its own.
- What the host prints on the terminal's printer is not saved.
- No Kermit; that is on the RP2350pc board.
- No `--exec` on Windows.
