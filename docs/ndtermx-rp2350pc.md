# ndtermx RP2350pc

**A Norsk Data terminal on your desk again, with no PC.** Load ndtermx into a small Olimex board, plug in a
monitor, a USB keyboard and a cable to the machine, and switch it on. There is no operating system and
nothing to log in to: the board is the terminal.

[Download](https://github.com/RetroCoreLabs/ndtermx/releases/latest) · [First start](#first-start) · [Wiring](#the-line-to-the-host)

**The Olimex RP2350pc board.** Picture: Olimex.

![The Olimex RP2350pc, a small red circuit board with four USB sockets, an HDMI socket, a memory card slot and two black connectors for serial lines.](images/readme/rp2350pc-board.jpg)

> **Only for this board.** ndtermx RP2350pc runs on the
> [Olimex RP2350pc](https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/) and on nothing else. It does not
> run on a Raspberry Pi Pico, a Pico 2 or a PC. For a PC, take [ndtermx](ndtermx.md) or [ndterm](ndterm.md).

## Why a board

- **It takes the place of a worn-out terminal.** Same screen, same keys, same line, on a monitor and
  a keyboard you can buy today.
- **It is always a terminal.** No updates, no desktop, no programs in the way.
- **It moves files.** Kermit brings files from the host to a USB stick or memory card, and back.
- **It finds faults.** Byte counts, a log of every byte with its time, the monitor's own data, and a list
  of the USB devices are all in the menu.
- **It works the console of an ND-100**, with the OPCOM tool: registers, memory, boot, program loading.

## What you need

| Part | Notes |
|---|---|
| Olimex RP2350pc | RP2350B chip, 16 MB flash, 8 MB PSRAM, HDMI, four USB-A sockets, two UEXT connectors, microSD |
| HDMI monitor | It must take 640 x 480, 720 x 400, 720 x 480 or 640 x 400 |
| USB keyboard | In one of the four USB-A sockets |
| Power | USB-C in the socket USB-PWR1 |
| A line to the host | A USB serial adapter, or a 3.3 V serial line on UEXT1 or UEXT2 |
| USB mouse (optional) | Works as the light pen |
| USB stick or microSD card (optional) | For files, pictures of the screen and logs. FAT12, FAT16, FAT32 or exFAT; not NTFS |

## First start

1. **Load the program.** Follow [Get started](getting-started.md#the-rp2350pc-board), or
   [the long description](../c/docs/rp2350pc/flashing.md) with every way to do it.
2. **Connect the board**: monitor in HDMI, keyboard in a USB-A socket, power in **USB-PWR1**. Leave **USB-PGM1
   empty**; a cable there switches the keyboard off.
3. **Switch on.** The terminal comes up, with a status line at the bottom. A black screen or "no signal"?
   Press **Win+Right** to try the next video mode; the board needs no picture for that.
4. **Press F12** and choose **Line**. Pick the line your cable is on, then its Speed and Frame, then Connect.
5. **Press Esc** to wake SINTRAN, and log in. The line is remembered for the next start.
6. **Set the keyboard** if the letters are wrong: F12, Config, PC keyboard layout for the keyboard you
   plugged in, and Keyboard language for what the host expects.

### Learn it in a quarter of an hour

1. Press **Alt+H** for HJELP and **Alt+X** for SLUTT in a SINTRAN program.
2. Press **Win+S**. The picture of the screen is now a file on the stick. Find it under F12, Files, in the
   folder `SCREENSHOTS`, and press Return to see it.
3. Press **Win+Space** for a screen saver, and any key to come back.
4. Open F12, Information, Statistics, and type something: the byte counts show if the line works.
5. Open F12, Config, Colours, and choose your screen.

## The line to the host

The menu row **Line** lists every line there is:

| Line | What it is |
|---|---|
| USB 1, USB 2 | A USB serial adapter in a USB-A socket: CDC-ACM, FTDI, CP210x, CH34x or PL2303. The first start uses the first one, at 9600 baud, 8N1 |
| UEXT2 | A 3.3 V serial line |
| UEXT1 | A 3.3 V serial line. The board's own log uses this connector until you choose it |

| Setting | Choices |
|---|---|
| Speed | 300, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 |
| Frame | 8N1, 7E1, 7O1, 8E1, 8O1, 8N2, 7N2. Norsk Data's normal setting is 7E1 |

**3.3 V only on UEXT.** Nothing sits between those pins and the chip. RS-232 can destroy the board:
put an RS-232 converter between them.

| Connector | Pin 3 | Pin 4 | Pin 2 |
|---|---|---|---|
| UEXT2 | TX out of the board (GPIO38) | RX into the board (GPIO39) | GND |
| UEXT1 | TX out of the board (GPIO0) | RX into the board (GPIO1) | GND |

Board TX goes to the host's RX, board RX to the host's TX, GND to GND. Pin 1 is +3.3 V; do not join the 3.3 V
pins of two powered boards. The source of every pin is in [the hardware notes](../c/docs/rp2350pc/hardware.md).
Cables, plugs and fault finding for a real ND-100: [A serial line to an ND-100](nd100-serial-line.md).

## The USB sockets

The chip has one USB port. It serves the four USB-A sockets **or** the socket USB-PGM1, never both:

| USB-PGM1 | USB-A sockets | USB serial to a PC | UEXT lines |
|---|---|---|---|
| Empty, power in USB-PWR1 | work | no | work |
| Cable to a PC | off | works | work |

## The screen

- 80 columns by 25 rows as a TDV 2200, 24 rows as a VT100, in the letters of the terminal's ROM.
- **Four video modes**: 640 x 480 at the first start, 720 x 400, 720 x 480 and 640 x 400. **Win+Left** and **Win+Right**
  step through them, also with no picture on the monitor. No restart is needed.
- **Colours**: the same twelve sets as ndtermx, and two of your own. The picture has two colours at a time.
- **Graphics**: the TDV 2200 graphics board, and Tektronix 4014 pictures as a VT100.
- **The light pen** is the USB mouse. Its speed is a setting.
- **The status line** has the terminal type, the line, the lamps from the host, and tx and rx. **Win+B**
  turns it on and off. It calls the program `ndterm`.

### Screen savers

Matrix, ND logo, Starfield, Game of Life, Wire shapes, Fireworks, Northern lights, Punched tape, Lissajous
and Blank. Random picks one, and a new one each 10 minutes. They start after 1 to 60 minutes with no key or
mouse, or never, as set under Config, or at once with **Win+Space**. Any key ends them and is not sent to the host.

## The keyboard

The Tandberg keys are on a normal PC keyboard:

| Press | To get |
|---|---|
| Alt+H, F9, F11 | HJELP |
| Alt+X, End | SLUTT |
| Alt+A, Alt+S | ANGRE, STRYK |
| Alt+K, Alt+Y | KOPI, FLYTT |
| Alt+U, F10, or the Windows key alone | FUNK |
| F1 to F8 | PUSH P1 to P8 |

The rest is in [the PC keyboard map](../c/docs/pc-keymap.md), and each Alt key can be given another
TDV key under Config, ALT keys.

There are two language settings. **PC keyboard layout** is the keyboard you plugged in: automatic, US, Norwegian,
Swedish, Danish or German. **Keyboard language** is what the terminal is to the host; there are 12.

### Shortcuts of the board

| Keys | What they do |
|---|---|
| F12 | Open and close the menu |
| Win+S, or Ctrl+Alt+S | Save a picture of the screen on the stick or card |
| Win+E | Open the command window |
| Win+B | Status line on or off |
| Win+Left, Win+Right | The previous or the next video mode |
| Win+Space | Start the screen saver |
| Ctrl+Alt+T | Log every key and every byte on the line; again to stop |

## The F12 menu

Up, Down and Return choose, Esc goes back one page, F12 closes it.

| Page | What is there |
|---|---|
| Line | The serial line, its speed and frame, Connect |
| Send | Any TDV key by name, a break, receive a file by Kermit, the OPCOM tool |
| Screen | Clear the screen, what the monitor says about itself, and tests: a grid, a frame, the character pages, the light pen |
| Files | The files on the stick or card; wipe and format the memory card |
| Information | Statistics of the line, the board's hardware, the USB devices, the last lines of the log, the command window |
| Config | The settings below |

| Config row | What it does |
|---|---|
| Emulation | TDV 2200 or VT100 |
| Keyboard language, PC keyboard layout | See [The keyboard](#the-keyboard) |
| Local echo | Shows what you type, for a host that does not send it back |
| Enter sends | CR, LF, or both |
| PUSH keys, ALT keys | What P1 to P16 send, and which TDV key each Alt key presses |
| Mouse speed | 1, 2, 3, 4, 6 or 8 times |
| Video mode, Colours, Status bar | See [The screen](#the-screen) |
| Screen saver, Saver starts | Which one, and after how many minutes |
| Save files to | USB stick or memory card |
| Data log | Writes every byte in and out to `DATA.LOG`, with the time |
| Kermit auto-recv | A Kermit send from the host starts the receive by itself |

The settings are kept in the board's flash and are there after a power cut.

## Files

F12, Files shows what is on the USB stick or the memory card.

| Key | What it does |
|---|---|
| Return | Opens a folder, shows a `.BMP` picture, draws a `.PLT` plot |
| F1, F2 | Draw a Tektronix plot, at once or slowly |
| F3 | View the file as text or hex |
| F4 | Send the file to the host with Kermit |
| F5, F6 | Copy, rename |
| F7, F8 | New folder, delete |
| F9 | Change between stick and memory card |
| F10 | Kermit |

What the board writes itself:

| File | What it is |
|---|---|
| `SCREENSHOTS/SHOT0001.BMP` and up | Pictures from Win+S |
| `DOWNLOADS/` | Files that came by Kermit |
| `LOG.TXT`, `LOG.OLD` | The board's own log. At 4 MB it is renamed and a new one is started |
| `DATA.LOG` | The data log |
| `OPCOM.LOG` | The log of the OPCOM tool |

## Moving files with Kermit

- **From the host to the board**: choose F12, Send, Kermit receive, then start the send on the host. With
  Kermit auto-recv on, starting it on the host is enough.
- **From the board to the host**: start the receive on the host, then mark the file on the Files page and press F4.
- **Esc** stops a transfer.

## The OPCOM tool

F12, Send, **OPCOM tool**, with the board's line on the console of an ND-100 whose processor is stopped:

- read and change the registers of all 16 levels, the internal registers and the memory
- see memory as instructions, step, set a breakpoint, start at an address
- read and write a device register, boot from a device
- load BPUN and a.out16 programs from the stick into memory, and save memory to a file

[Its own page](../c/docs/opcom-tool.md) has every key, and a list of what has not yet been tried on a real machine.

## The command window

**Win+E** opens a window for one-line commands. The same commands can be typed on a PC over the USB-PGM1 cable.

| Command | What it does |
|---|---|
| `help` | Lists them all |
| `key NAME`, `type TEXT`, `mouse DX DY BUTTONS` | Press keys, type text, move the mouse |
| `screen`, `shot` | The screen as text in the log, a picture on the stick |
| `menu`, `settings`, `hw`, `usb` | Show the menu, the settings, the hardware, the USB devices |
| `saver N`, `pen`, `pen status` | Screen saver number N (0 is random), light pen test |
| `cat FILE`, `rm FILE` | Show or delete a file |
| `put NAME`, `get NAME` | Move a file from or to the PC |
| `play FILE`, `plot FILE [BAUD]` | Feed a file into the terminal, draw a plot |
| `kermit cdc receive`, `kermit cdc send FILE` | Kermit over the USB cable to a PC |
| `sd info`, `sd ls`, `sd write`, `sd format`, `sd speed`, `sd raw` | Look at, test and format the memory card |
| `reboot` | Start the board again |

## When something is wrong

| What you see | Try this |
|---|---|
| No picture | Win+Right, a few times. Then another cable or monitor |
| The keyboard does nothing | Take the cable out of USB-PGM1 |
| Nothing from the host | Press Esc. Then look at F12, Information, Statistics: do the bytes out and in go up? |
| Garbage from the host | The wrong speed or frame. Try 7E1 |
| The stick is not seen | It must be FAT12, FAT16, FAT32 or exFAT, not NTFS |
| The board starts again by itself | It watches itself and restarts if it hangs. The reason is in `LOG.TXT` |

The small lamp LED1 blinks as long as the program runs: slowly when all is well, fast when it had no room
for the terminal.

## What it does not do

- No telnet or SSH: the board has no network, no Wi-Fi and no Bluetooth.
- No TrueType letters, and no keyboard on the screen.
- 80 columns only.
- What the host prints on the terminal's printer is not saved.

Not yet tried: Kermit over a UEXT line to a real host, and two USB sticks at once.

## Build it yourself

The file in the release is ready to load. To build your own you need the Raspberry Pi pico-sdk and the Arm compiler:

```bash
PICO_SDK_PATH=<pico-sdk folder> make c-rp2350pc    # gives c/build-rp2350pc/ndtermx_rp2350pc.uf2
```

[The build notes](../c/ports/rp2350pc/README.md) have the versions and the build without the log.
