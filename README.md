# ndtermx

<img src="src/shared/assets/ndtermx.svg" alt="ndtermx icon: an amber chip with a terminal prompt on it" width="96" align="right">

[![CI](https://github.com/RetroCoreLabs/ndtermx/actions/workflows/ci.yml/badge.svg)](https://github.com/RetroCoreLabs/ndtermx/actions/workflows/ci.yml)
[![Build & Release](https://github.com/RetroCoreLabs/ndtermx/actions/workflows/build-release.yml/badge.svg)](https://github.com/RetroCoreLabs/ndtermx/actions/workflows/build-release.yml)
[![release](https://img.shields.io/github/v/release/RetroCoreLabs/ndtermx)](https://github.com/RetroCoreLabs/ndtermx/releases)
[![licence](https://img.shields.io/github/license/RetroCoreLabs/ndtermx)](LICENSE)
[![downloads](https://img.shields.io/github/downloads/RetroCoreLabs/ndtermx/total)](https://github.com/RetroCoreLabs/ndtermx/releases)

**ndtermx brings back the Tandberg TDV 2200 terminal of the Norsk Data computers: in a shell
window, in a desktop window, in a web page, and as a small box of its own with a monitor and a
keyboard.**

[The programs](#the-programs) · [Get started](docs/getting-started.md) · [Download](https://github.com/RetroCoreLabs/ndtermx/releases/latest) · [Building](#building-from-source) · [About the TDV 2200](#about-the-tdv-2200)

There are four versions. They show the same terminal, in four different places:

| Version | What it is | Runs on | Full guide |
|---|---|---|---|
| [**ndterm**](#ndterm-in-the-shell-window) | A text program **inside** the shell window you have. Draws with Unicode letters | Windows, Linux, macOS, FreeBSD, NetBSD, OpenBSD | [ndterm](docs/ndterm.md) |
| [**ndtermx**](#ndtermx-in-its-own-window) | A graphics program that opens a window **of its own** (SDL 2): the terminal's own letters, graphics, and its keyboard to click on | Windows, Linux, macOS, FreeBSD, NetBSD, OpenBSD | [ndtermx](docs/ndtermx.md) |
| [**ndtermx RP2350pc**](#ndtermx-rp2350pc-a-terminal-with-no-pc) | A terminal **with no PC**: a small board with a monitor and a keyboard | **Only** the Olimex RP2350pc board | [ndtermx RP2350pc](docs/ndtermx-rp2350pc.md) |
| [**The web library**](#the-web-library-in-a-browser) | A building block for programmers: the terminal in a web page | A browser | [Web library](docs/web-library.md) |

**[Download the latest release](https://github.com/RetroCoreLabs/ndtermx/releases/latest)** for Windows, Linux and
the RP2350pc board, then follow **[Get started](docs/getting-started.md)**: from the download to a logged-in terminal.

**ndtermx playing back a recorded session with a Norsk Data machine.** SINTRAN III's configuration
program: first its menu, then four of its pages.

![ndtermx playing back a recorded session with SINTRAN III's configuration program: the menu at the top, then four of its pages one after the other, BACKGROUND, IO-COMM, LAMU and SCSI, in green letters.](docs/images/readme/demo.gif)

A Norsk Data machine expects a TDV 2200 at the other end of its line: the HJELP and SLUTT keys,
the message lamps, the national characters, the graphics board. Its editors and office programs
(PED, NOTIS) are written for that keyboard and that screen. ndtermx is that terminal, rebuilt from
the terminal's own manuals and its own firmware, so the programs work as they did.

## The programs

ndterm, ndtermx and ndtermx RP2350pc are built on one terminal library in C. They share the same screen
code, the same keyboard map, the same menu and the same settings, so moving from one to another
changes nothing about how the terminal behaves. The web library is written in TypeScript; the tests
compare the two with each other.

| | ndterm | ndtermx | ndtermx RP2350pc | Web library |
|---|---|---|---|---|
| TDV 2200 and VT100 | yes | yes | yes | yes, and TDV 2215 |
| Telnet and SSH | yes | yes | no network | your page does it |
| Serial line | yes | yes | yes | your page does it |
| The terminal's own letters | the shell's font | yes, or TrueType | yes | yes |
| Graphics board, Tektronix plots | no | yes | yes | no |
| Keyboard on screen | no | yes | no | yes |
| OPCOM tool for the ND-100 console | yes | yes | yes | no |
| Kermit file transfer | no | no | yes | no |
| Screen savers | no | no | yes | no |

### ndterm, in the shell window

For those who live in a shell. Start it in a terminal window, or on a server you reach through SSH. It
uses the letters of the window it runs in, turned into Unicode, so Æ, Ø, Å and the line drawing look right.
The two lines at the bottom belong to ndterm: its status and its keys. **[Everything about ndterm](docs/ndterm.md)**

![ndterm in a shell window: the SINTRAN III configuration menu in the letters of the shell, with the status line and the key bar at the bottom.](docs/images/readme/ndterm.png)

### ndtermx, in its own window

For the real look. Every letter is drawn dot by dot as the TDV 2200 drew it. Below the terminal is its own
keyboard, for the keys a PC does not have: click a key to press it. Shift+F11 shows or hides the keyboard.
**[Everything about ndtermx](docs/ndtermx.md)**

![ndtermx with the drawn TDV 2200 keyboard under the screen: the configuration menu of SINTRAN III above, every key of the terminal below, with the status lamps, the editing keys and the function keys.](docs/images/readme/ndtermx.png)

**ndtermx drawing graphics.** The office program NOTIS-BG fills in a form, then draws a bar chart and
a pie chart on the terminal's graphics board.

![ndtermx showing the graphics board: a NOTIS-BG form being filled in, then a bar chart of car sales and a round pie chart being drawn line by line in green.](docs/images/readme/charts.gif)

### ndtermx RP2350pc, a terminal with no PC

For a terminal that is only a terminal. Load it into an Olimex RP2350pc, plug in a monitor, a USB keyboard and
the line to the machine, and switch on. It also moves files with Kermit to a USB stick. It runs on this board
and on no other. **[Everything about ndtermx RP2350pc](docs/ndtermx-rp2350pc.md)**

The picture shows the board itself. Picture: Olimex.

![The Olimex RP2350pc, a small red circuit board with four USB sockets, an HDMI socket, a memory card slot and two black connectors for serial lines.](docs/images/readme/rp2350pc-board.jpg)

### The web library, in a browser

For programmers who want the terminal in a web page. The picture shows its demo page: the buttons at the top only
try things out (terminal type, colours, tests, keyboard language), the terminal is in the middle, and
the TDV 2200 keyboard is at the bottom. **[Everything about the web library](docs/web-library.md)**

![The web library in a browser: the demo page with the same SINTRAN III screen and the TDV 2200 keyboard in Norwegian.](docs/images/readme/web.png)

## Why it exists

The real TDV 2200 is rare now, and a PC terminal program that says "VT100" leaves out exactly
what the Norsk Data programs depend on: the function keys with their own codes, the lamps the
host switches on and off, the seven-bit national character sets, the privacy message line, the
Tektronix-style graphics board.

ndtermx answers to the host as the TDV 2200/9 S does. Its behaviour is checked against
measurements of a real terminal's firmware: 653 host byte sequences and 1142 key presses, each
compared cell by cell (`src/shared/spec/tdv2200/`, run by `src/c/tests/test_tdv_spec.c`). Where the library
differs from the measured terminal on purpose, the test names the case and the reason.

## What you can use it for

- **Log in to SINTRAN III** on an ND-100 or ND-500, real or emulated (nd100x, nd500x), by telnet,
  SSH or a serial line.
- **Use the full-screen programs** with their own keys: HJELP, SLUTT and the other TDV keys
  are on the PC keyboard with Alt, the PUSH keys on F1 to F8 (the map:
  [docs/c/pc-keymap.md](docs/c/pc-keymap.md)).
- **See graphics**: the TDV 2200 graphics board and a Tektronix 4014 picture, also from a plot
  file (`--plot`).
- **A terminal on the desk with no PC**: the RP2350pc box takes a USB keyboard, shows the
  screen on HDMI and talks to the host over a 3.3 V serial line.
- **Move files** to and from the host with Kermit (RP2350pc box).
- **Run VT100 programs** too: every program also has a VT100 mode (`-m vt100`).

## Status

Version 0.3.0, [released on 25 December 2026](https://github.com/RetroCoreLabs/ndtermx/releases/latest). What works today:

- The TDV 2200 and VT100 terminals in the C library, with all 653 measured host sequences and
  1142 measured key presses passing (one case differs on purpose: ESC # 6 keeps 40 cells).
- ndterm and ndtermx, built and tested on every push on Linux (x64 and arm64), Windows, FreeBSD,
  NetBSD and OpenBSD. macOS is not built there at the moment. On 25 December 2026 all 37 C tests
  passed, and all 1366 unit tests of the web library.
- ndtermx RP2350pc on the board: HDMI picture, USB keyboard, serial line, F12 menu, files on
  USB stick and microSD card, Kermit, screenshots and BMP pictures.

Not yet tried: two USB sticks at once on the board, and Kermit over the board's serial line to
a real host.

## Prerequisites

To run a downloaded program you need none of these; see [Get started](docs/getting-started.md). They are for
building it yourself.

| # | Requirement | Needed for | How to check |
|---|---|---|---|
| P1 | CMake 3.16 or newer and a C11 compiler (gcc or clang) | every C program | `cmake --version` |
| P2 | SDL 2 (on Windows `sdl2-compat`, which stands in for it) | ndtermx | `sdl2-config --version` |
| P3 | OpenSSL (not on Windows, which uses its own crypto) | SSH connections | `openssl version` |
| P4 | The git submodules (SDL_ttf with FreeType, libssh2) | ndtermx fonts, SSH | `git submodule status` |
| P5 | The Raspberry Pi pico-sdk, `PICO_SDK_PATH` set | the RP2350pc build | `echo $PICO_SDK_PATH` |
| P6 | Node.js 20 or 22 | the web library | `node --version` |
| P7 | On Windows: Windows 10 or later, 64-bit, and [MSYS2](https://www.msys2.org) with its CLANG64 environment | the programs on Windows | `echo $MSYSTEM` says `CLANG64` |

## Quick start

1. Download the file for your machine from the [latest release](https://github.com/RetroCoreLabs/ndtermx/releases/latest)
   and unpack it. There is no installer.
2. Start the program with the address of the machine:

```bash
./ndtermx nd100 23            # its own window, telnet to a host named nd100
./ndterm --ssh user@host      # in this shell window, by SSH
```

On Windows double-click `ndtermx.exe`, or type `.\ndterm.exe` in Windows Terminal. With no address the
program opens its list of hosts.

3. For SINTRAN III press **Esc** and log in. **F12** opens the menu, **Alt+H** is HJELP, **Ctrl+F12** quits.

[Get started](docs/getting-started.md) has every step, also for the RP2350pc board, and what to do when something is wrong.

## Building from source

On Ubuntu; the packages have other names elsewhere:

```bash
sudo apt install -y build-essential cmake git libsdl2-dev libssl-dev
git clone --recursive https://github.com/RetroCoreLabs/ndtermx.git
cd ndtermx
cmake -S src/c -B src/c/build -DCMAKE_BUILD_TYPE=Release
cmake --build src/c/build
src/c/build/apps/ndterm nd100 23          # telnet to a host named nd100
src/c/build/apps/ndtermx --ssh user@host  # the window program, by SSH
```

On Windows, install [MSYS2](https://www.msys2.org), open "MSYS2 CLANG64" from the Start menu
(not one of the other MSYS2 windows) and type:

```bash
pacman -Syu                           # if the window closes, open it again and repeat
pacman -S --needed git mingw-w64-clang-x86_64-{clang,cmake,ninja,sdl2-compat}
git clone --recursive https://github.com/RetroCoreLabs/ndtermx.git
cd ndtermx
cmake -S src/c -B src/c/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build src/c/build
src/c/build/apps/ndtermx.exe nd100 23
```

To work on it: the C library, the programs and the tests:

```bash
# from the repository root
git submodule update --init --recursive
cmake -S src/c -B src/c/build -DCMAKE_BUILD_TYPE=Debug
cmake --build src/c/build
cd src/c/build && ctest </dev/null
```

The RP2350pc firmware: see [ndtermx RP2350pc](docs/ndtermx-rp2350pc.md). The web library:
`npm install`, `npm run build`, `npm test`, all in `src/web/`.

## Repository layout

| Folder | What is in it |
|---|---|
| `src/c/` | The C library (`src/c/shared/terminal`), the connection library rtnet (`src/c/shared/net`), the programs (`src/c/ndterm`, `src/c/ndtermx`, `src/c/ndtermx-rp2350pc`) and what they share (`src/c/shared/ui`), tests and tools |
| `docs/c/` | Notes on the C side: drawing rules, the PC key map, Tektronix graphics, the RP2350pc hardware |
| `src/shared/spec/tdv2200/` | The measured TDV 2200/9 S behaviour the tests check against (generated, never edited) |
| `src/shared/` | What both sides use: that specification, recordings of real hosts (`test-data`), icons and plot files (`assets`) |
| `src/web/` | The TypeScript web library (`src/web/shared`), its demo page and its tests |
| `docs/` | These pages |
| `docs/site/` | What makes the documentation site from the pages and the source |

## Current limitations

- What a host prints on the terminal's printer (CSI i) is counted but not saved by ndterm, ndtermx and the board.
  The demo page of the web library shows it and saves it.
- There is no download for macOS or the BSDs; build from source there.
- The web library is not on npm; build it from this repository.

## About the TDV 2200

The Tandberg TDV 2200 was a terminal of Norsk Data computers: a screen of 80 by 25 characters, a keyboard with keys named in Norwegian (HJELP, SLUTT, ANGRE),
message lamps, and on the 9 S model a graphics board. Norsk Data's operating system
SINTRAN III and its programs drive the terminal with escape sequences of their own. The
manuals of the TDV 2215 and the firmware of a TDV 2200/9 S are the sources this project follows.

## Releases

They are on the [release page](https://github.com/RetroCoreLabs/ndtermx/releases). A tag `v*` makes one, with these files:

| File | For | How it is built |
|---|---|---|
| `ndterm-linux-x64.tar.gz`, `ndterm-linux-arm64.tar.gz` | Linux | CMake on Ubuntu 22.04 |
| `ndterm-windows-x64.zip` | Windows 10 or later, 64-bit | CMake in MSYS2 CLANG64 |
| `ndtermx-rp2350pc.zip` | the RP2350pc box | the pico-sdk; holds the `.uf2` file and how to load it |
| `SHA256SUMS.txt` | all of the above | `sha256sum` |

The Linux and Windows files hold both ndterm and ndtermx.

To make a release, put the new number in `package.json`, commit it, and push a tag with the same number:

```bash
git tag v0.4.0
git push origin v0.4.0
```

If the tag and `package.json` differ, or a build or test fails, nothing is published.

## Documentation

All of it, with every function and class of the libraries, is at
<https://retrocorelabs.github.io/ndtermx/>. The pages:

- [Get started](docs/getting-started.md) - download, start, connect, the first keys
- [ndterm](docs/ndterm.md) - the shell window program
- [ndtermx](docs/ndtermx.md) - the window program
- [ndtermx RP2350pc](docs/ndtermx-rp2350pc.md) - the stand-alone box
- [A serial line to an ND-100](docs/nd100-serial-line.md) - cables, pins, card switches and fault finding with SINTRAN
- [The web library](docs/web-library.md) - `@retroterm/web` for web pages
- [The C library](src/c/README.md) - building, the comparisons with TypeScript and C#, rtnet
- [The PC keyboard map](docs/c/pc-keymap.md) - which PC key gives which TDV key
- [The OPCOM tool](docs/c/opcom-tool.md) - work on the console of an ND-100
- [Drawing rules](docs/c/rendering.md) - how a screen becomes pixels
- [Tektronix graphics](docs/c/tektronix.md) - the graphics board and the 4014
- [Spec cases that differ](docs/c/tdv-spec-bugs.md) - where the library is not the measured terminal, and why

## Contributing

See [CONTRIBUTING.md](.github/CONTRIBUTING.md). A security problem is reported in private:
[SECURITY.md](.github/SECURITY.md).

## Acknowledgements

- [SDL 2](https://www.libsdl.org/) and [SDL_ttf](https://github.com/libsdl-org/SDL_ttf) with FreeType draw the window of ndtermx.
- [libssh2](https://github.com/libssh2/libssh2) makes the SSH connections.
- The [DejaVu fonts](https://dejavu-fonts.github.io/) are built into ndtermx.
- The Raspberry Pi [pico-sdk](https://github.com/raspberrypi/pico-sdk) carries the RP2350pc box.
- The plot files in `src/shared/assets/tek/` have their sources and licences in its [README](src/shared/assets/tek/README.md).

## Licence

MIT. See [LICENSE](LICENSE).
