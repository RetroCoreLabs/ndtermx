# ndterm

ndterm is the TDV 2200 terminal inside the shell window you already have. It draws the
terminal's screen with ANSI codes and UTF-8 characters, reads your keys, and talks to the host
by telnet, SSH or a serial line. One program and nothing to install with it.

![ndterm in a shell window: the configuration menu of SINTRAN III, with the status line and the key bar at the bottom.](images/readme/ndterm.png)

## Starting it

```bash
ndterm nd100 23                       # telnet to host nd100, port 23
ndterm --ssh user@host -p 2222        # SSH
ndterm --serial /dev/ttyUSB0 19200    # a serial line at 19200 baud
ndterm -m vt100 --exec vttest         # a program of this machine, as a VT100
ndterm                                # no address: F12 opens the menu to connect
```

The whole command line, the same for ndterm and ndtermx (`c/apps/common/options.h`):

| Option | What it does |
|---|---|
| `ADDRESS [PORT]` | Host to connect to; telnet unless one of the three below is given |
| `--telnet`, `--ssh`, `--serial` | The kind of the address. For a serial port the number after the device is its speed |
| `-p PORT` | The port, as `ssh -p` takes it |
| `-m tdv2200` or `-m vt100` | The terminal model |
| `-l LANGUAGE` | Keyboard language: `no dk sv de us fr sds fao en ch fi is`. Without it: `no` for the TDV 2200, `us` for the VT100 |
| `--exec [PROGRAM ARGUMENTS]` | Run a program of this machine on a pseudo terminal; with no program, your shell. Linux, macOS and the BSDs |
| `--plot FILE.plt [--baud N]` | Show a Tektronix plot file; with `--baud` at the speed of a line of N baud |
| `--feed FILE` | Feed a file's bytes into the terminal at start |
| `--font rom\|truetype\|FILE.ttf` | The screen font (ndtermx) |
| `--mcp PORT` | An MCP server on 127.0.0.1:PORT, for driving the terminal from a script or a tool |
| `--shot FILE.ppm` | Write one picture of the screen and end (ndtermx) |
| `--help`, `--version` | |

## The menu

F12 opens the menu: connect and disconnect, TDV 2200 or VT100, keyboard language, send a TDV key
or a break, show and change the ALT keys, and quit. The program stays when the host closes the
connection, so you can connect again from the menu.

## The keys

The TDV keys are on the PC keyboard with Alt (Alt+H is HJELP and so on) and the PUSH keys on F1
to F8. The full map is in [the PC keyboard map](../c/docs/pc-keymap.md). Some shell windows keep
Alt keys for themselves; then send the key from the F12 menu.

## Settings

Settings are kept in `$XDG_CONFIG_HOME/ndterm/ndterm.ini`, or `~/.config/ndterm/ndterm.ini`, or on
Windows `%APPDATA%\ndterm\ndterm.ini`. The menu writes the file; it can also be edited by hand.

## Where it runs

Linux, macOS, FreeBSD, NetBSD, OpenBSD and Windows (the Windows console). `--exec` is not built
on Windows.
