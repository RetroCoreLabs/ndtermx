# ndtermx on the Olimex RP2350pc

**State: design only.** Nothing on this page is built yet. It describes what is planned, so that
the design can be checked before code is written. Every hardware fact comes from the board's own
papers in this folder; see [hardware.md](hardware.md) for the source of each one.

![How ndtermx uses the RP2350pc](images/architecture.svg)

## What the RP2350pc is

The [Olimex RP2350pc](https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/) is a small
open-hardware computer board built round the Raspberry Pi RP2350B microcontroller. It has:

- the RP2350B: two processor cores and 520 KB of RAM on the chip
- 16 MB flash (W25Q128) for the program, and 8 MB PSRAM (APS6404L)
- an HDMI socket, wired straight to the chip's HSTX video pins (GPIO12 to GPIO19)
- four USB-A sockets behind a USB hub (FE1.1s), for keyboards and other USB devices
- two USB-C sockets: USB-PGM1 for programming (and data), USB-PWR1 for power only
- two UEXT connectors with 3.3 V serial lines, a microSD socket, audio, a battery charger
- a reset button (RST1) and a boot button (BOOT1)

The board has no radio: no Bluetooth and no Wi-Fi.

## What the software does

ndtermx on the RP2350pc turns the board into a stand-alone terminal: an HDMI monitor, a PC
keyboard and a serial line, and no PC in between. It runs the same RetroTerm C library as the PC
versions of ndterm and ndtermx, so it behaves as a Norsk Data TDV 2200 or a VT100:

- **Screen:** 80 x 25 text in the TDV 2200 ROM font, sent to the monitor as a 640 x 480 HDMI
  picture. The text fills 640 x 350 in the middle. The picture is kept at one bit per dot (38 KB
  of the chip's RAM).
- **Keyboard:** a normal USB PC keyboard in one of the four USB-A sockets (a wireless keyboard
  with its own USB plug works the same way). The special TDV keys come with ALT, as in the PC
  programs: Alt+H is HJELP, Alt+X is SLUTT, F1 to F8 and Alt+1 to Alt+8 are the PUSH keys, and
  the Windows key is FUNK. The whole map is in `docs/c/pc-keymap.md`.
- **Serial line:** a 3.3 V UART on a UEXT connector, to an ND-120 on an FPGA or to a TTL-to-USB
  cable, or USB CDC serial to a PC through USB-PGM1.
- **Menu:** F12 opens the same menu box as in ndtermx on the PC: model, keyboard language, serial
  line and speed, send a TDV key, send break.

### Simulated screen

![Simulated screen](images/screen-simulated.png)

This picture is **not taken from a board**. It is drawn by the RetroTerm C library's own
pixel drawer (`rt_dump`, the same code the board will use) from a text file, then reduced to one
bit per dot and placed in a 640 x 480 picture, the way the board is planned to do it. A real photo
or HDMI capture replaces it once the board runs.

No emulator for the RP2350 can show HSTX video today (as far as the research found; see
[software-options.md](software-options.md)), so pictures made by the library itself are the best
check before the hardware runs. The same way can be used later as an automatic test: a byte file
in, a picture out, compared with a stored picture.

## The one USB port

The RP2350 has a single USB port. On this board its wires go both to the USB hub and to the
USB-PGM1 socket, and a cable with power in USB-PGM1 holds the hub in reset (schematic, transistor
T1; user manual page 11). So the program works in one of two ways, chosen by the cable:

| USB-PGM1 | USB hub and keyboard | USB serial to a PC | UART on UEXT |
|---|---|---|---|
| empty (power through USB-PWR1) | works | no | works |
| cable to a PC | off | works (CDC) | works |

## Serial connections (3.3 V)

Nothing sits between these pins and the chip: they are 3.3 V only. Never connect them to RS-232
levels.

| Use | Connector | Pin | Signal |
|---|---|---|---|
| Main line (UART1) | UEXT2 | 3 | GPIO38, TX out of the board |
| | UEXT2 | 4 | GPIO39, RX into the board |
| Second line (UART0) | UEXT1 | 3 | GPIO0, TX |
| | UEXT1 | 4 | GPIO1, RX |
| Both | UEXT1 / UEXT2 | 1 | +3.3 V |
| | UEXT1 / UEXT2 | 2 | GND |

To an ND-120 on an FPGA or a TTL-to-USB cable: board TX to the other side's RX, board RX to the
other side's TX, GND to GND. Do not join the 3.3 V pins of two powered boards.

## How to use it (planned)

1. Build: `make c-rp2350pc` in the repository root. The result is
   `src/c/build-rp2350pc/ndtermx-rp2350pc.uf2`. Each GitHub release will also carry this file.
2. Load: hold BOOT1, press and release RST1, release BOOT1. The board shows up on the PC as a
   USB drive. Copy the `.uf2` file onto it; the board restarts with the new program. (This is
   the usual RP2350 way; not yet tried on this board.)
3. Connect the HDMI monitor and the keyboard, power the board through USB-PWR1, and wire the
   serial line as in the table above.
4. Switch on. The terminal starts with the settings kept in flash; F12 changes them.

## Settings (planned)

Kept in the board's flash, changed in the F12 menu. The names follow the settings of ndterm and
ndtermx on the PC (`src/c/shared/ui/settings.c`) so the menus match.

| Setting | Choices | Start value |
|---|---|---|
| Model | TDV 2200, VT100 | TDV 2200 |
| Keyboard language | the languages of ndterm (`-l`) | Norwegian |
| Serial line | UART1 (UEXT2), UART0 (UEXT1), USB CDC | UART1 |
| Speed | 1200 to 115200 | 9600 |
| Frame | 8N1, 7E1 and the other common ones | 8N1 |
| ALT keys | the TDV key for each Alt+key, as in ndtermx | as on the PC |

The start values are suggestions and not decided.

## What is not planned

- Telnet and SSH: the board has no network.
- 132 columns: 80 columns only (decided 5 December 2026).
- Bluetooth: the board has no radio (decided 5 December 2026).
- TrueType fonts: the ROM font only; the TrueType fonts are too big for the board.
- Tektronix graphics: comes after the Tektronix library of the PC versions
  (`docs/c/tektronix.md`); the one-bit picture is kept so the drawing can go into it later.

## Papers in this folder

- [hardware.md](hardware.md): how the board is wired, every fact with its source page
- [software-options.md](software-options.md): video, USB, build and other terminal projects
- [port-analysis.md](port-analysis.md): what in the C code goes to the board as it is and what
  must change first
- [flashing.md](flashing.md): loading a new program onto the board (BOOT1 and RST1)
- [debug-probe.md](debug-probe.md): the Raspberry Pi Debug Probe on UEXT1 (serial) and SWD1
  (debugging, needs a soldered header), with pictures
- [SOURCES.md](SOURCES.md): every downloaded paper and where it came from
- `RP2350pc-user-manual.pdf`, `RP2350pc_Rev_A1.pdf` (schematic), `kicad-RevA1/`, `datasheets/`
