# ndtermx RP2350pc

ndtermx RP2350pc turns an Olimex RP2350pc board into a TDV 2200 terminal of its own: an HDMI
monitor, a USB keyboard, a serial line to the host, and no PC in between. It runs the same C
library, the same menu and the same settings as ndterm and ndtermx on the PC.

![The Olimex RP2350pc, a small red circuit board with four USB sockets, an HDMI socket, a memory card slot and two black connectors for serial lines.](images/readme/rp2350pc-board.jpg)

The Olimex RP2350pc board. Picture: Olimex.

<!-- A recording that steps through screens taken on the board: SINTRAN log-in, PED, NOTIS,
     graphics, the menu. To be recorded through the SINTRAN bridge.
![Screens of ndtermx RP2350pc: SINTRAN, PED, NOTIS, graphics and the F12 menu](images/rp2350pc/screens.gif)
-->

## What you need

| Part | Notes |
|---|---|
| Olimex RP2350pc | RP2350B chip, 16 MB flash, 8 MB PSRAM, HDMI, four USB-A sockets, two UEXT connectors, microSD |
| HDMI monitor | 640 x 480, 720 x 400 or 720 x 480 at 60 or 70 Hz; the board reads what the monitor says it takes |
| USB keyboard | in one of the four USB-A sockets; a USB mouse works too |
| Power | USB-C in the USB-PWR1 socket |
| A line to the host | a 3.3 V serial line on UEXT1 or UEXT2, or a USB serial adapter in a USB-A socket |
| USB stick or microSD card (optional) | for the log, screenshots, pictures and files moved with Kermit |

**3.3 V only.** Nothing sits between the UEXT pins and the chip. Never connect them to RS-232
levels; use a level shifter for a real RS-232 line. Cables, pins and fault finding for a
real ND-100: [A serial line to an ND-100](nd100-serial-line.md).

## Wiring the serial line

| Line | Connector | Pin 3 | Pin 4 | Pin 2 |
|---|---|---|---|---|
| `uext2` | UEXT2 | TX out of the board (GPIO38) | RX into the board (GPIO39) | GND |
| `uext1` | UEXT1 | TX out of the board (GPIO0) | RX into the board (GPIO1) | GND |

Board TX to the host's RX, board RX to the host's TX, GND to GND. Pin 1 is +3.3 V; do not join
the 3.3 V pins of two powered boards. Source of every pin: [the board's hardware notes](../c/docs/rp2350pc/hardware.md).

The line is a setting: `uext1`, `uext2` or `usb` (a USB serial adapter). The board log can go to
the other UEXT connector, never to the one the line uses.

## The one USB port

The RP2350 has one USB controller. On this board it goes both to the USB hub (the four USB-A
sockets) and to the USB-PGM1 socket, and a cable with power in USB-PGM1 holds the hub in reset
(schematic, transistor T1; user manual page 11):

| USB-PGM1 | Keyboard and USB-A sockets | USB serial to a PC | UEXT line |
|---|---|---|---|
| empty, power through USB-PWR1 | work | no | works |
| cable to a PC | off | works | works |

So for normal use: power in USB-PWR1, USB-PGM1 empty.

## Loading the firmware

1. Build (needs the Raspberry Pi pico-sdk, `PICO_SDK_PATH` set): `make c-rp2350pc` in the
   repository root. The file is `c/build-rp2350pc/ndtermx_rp2350pc.uf2`.
2. Hold BOOT1, press and release RST1, release BOOT1. The board shows up on the PC as a drive
   named `RP2350`.
3. Copy the `.uf2` file onto that drive. The board starts the new firmware by itself.

A board that already runs ndtermx and has a USB cable to the PC can also be sent to step 2 by
opening its USB serial port at 1200 baud. Details: [flashing](../c/docs/rp2350pc/flashing.md).

## The screen

- 80 x 25 characters in the TDV 2200 ROM font, sent to the monitor over HDMI.
- A status line under the terminal (on or off: Win+B, or the menu).
- Four video modes: 640 x 480, 720 x 400, 720 x 480 and 640 x 400, changed without a restart. Win+Left and Win+Right step through
  them, so a monitor that shows nothing can be fixed without seeing the menu.
- The graphics board of the TDV 2200 and the Tektronix 4014 picture of the VT100.
- A light pen test (TDV 2200), with the USB mouse as the pen.
- Screen savers, started after some minutes with no key (a setting) or at once with Win+Space.
  Saver 10 is a plain black screen.

## The keyboard

The TDV keys are on the PC keyboard as in ndterm and ndtermx: Alt with a letter for the named
keys (Alt+H is HJELP), F1 to F8 for the PUSH keys. The full map:
[the PC keyboard map](../c/docs/pc-keymap.md). The layout of the PC keyboard itself (Norwegian,
US and so on) is a setting in the menu, apart from the keyboard language of the terminal.

### Windows-key shortcuts

| Keys | What they do | Where in the code |
|---|---|---|
| F12 | Open and close the menu | `c/apps/common/app.c` |
| Win+E | Open the command window | `c/ports/rp2350pc/main.c`, `debug_key` |
| Win+S, or Ctrl+Alt+S | Save a screenshot of the whole HDMI picture to the stick or card | `c/ports/rp2350pc/main.c`, `debug_key` |
| Win+B | Status line on or off | `c/ports/rp2350pc/main.c`, `video_key` |
| Win+Left, Win+Right | The previous or the next video mode | `c/ports/rp2350pc/main.c`, `video_key` |
| Win+Space | Start the screen saver; any key ends it | `c/apps/common/app.c` |
| Ctrl+Alt+T | Log every key and every line byte (trace), and back | `c/ports/rp2350pc/main.c`, `debug_key` |

## The F12 menu

The first page: Connect or Disconnect, the line, and the groups below. Esc goes back one page.

| Group | Rows |
|---|---|
| Send | send a TDV key, send a break, receive a file by Kermit |
| Screen | clear the screen, what the monitor says of itself, Tests (test pictures, frame, light pen test) |
| Files | the files on the stick or card (two-line key bar: F3 view, F5 copy, F6 rename, F7 new folder, F8 delete, F9 stick or SD, F1 plot, F2 slow plot, F4 send, F10 Kermit), format the SD card |
| Information | byte counts, the board's chip and memory, the USB devices, the last log lines, the command window |
| Config | model, language, local echo, what Return sends, the PUSH keys, the ALT keys, PC keyboard layout, mouse speed, video mode, colours, status line, screen saver and its wait, stick or SD, logging the line's bytes to a file, Kermit starts by itself |

Settings are kept in the board's flash.

## Files

Files go to the USB stick or to the microSD card, as the Config row says (F9 on the Files page
switches too). The log is `LOG.TXT`; at
4 MB it is moved to `LOG.OLD` and a new one is started. Screenshots are BMP files. The Files page
shows a BMP picture full screen and a `.plt` file as a Tektronix plot.

## Kermit

Files move between the host and the stick or card by Kermit: the Send group waits for a file
from the host, and F4 on the Files page sends one. With the Config row "Kermit starts by itself"
on, a Kermit send from the host starts the receive without the menu.

Not yet tried: Kermit over a UEXT line to a real host.

## The command window

Win+E opens a window where one-line commands are typed; the same commands come over USB from a
PC. `help` lists them: send keys and text, `screen` (the screen as text), `shot`, `cat`, `rm`,
`play FILE` and `plot FILE [BAUD]`, `put` and `get` (files to and from the PC), `sd ...`,
`settings`, `reboot`.

## What it does not do

- No telnet or SSH: the board has no network.
- 80 columns only; no 132.
- No Bluetooth or Wi-Fi: the board has no radio.
- The ROM font only; no TrueType font.

## More

The board papers are in [c/docs/rp2350pc/](../c/docs/rp2350pc/README.md): how every pin is
wired with its source page, the debug probe, and the hardware datasheets.
