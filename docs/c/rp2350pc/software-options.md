# RP2350pc: software options for the C11 terminal

Board: Olimex RP2350pc (RP2350B).
Product page: https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/
Schematic Rev A1 (PDF): https://github.com/OLIMEX/RP2350pc/blob/main/HARDWARE/RP2350pc-Rev.A1/RP2350pc_Rev_A1.pdf
User manual (PDF): https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/resources/RP2350pc-user-manual.pdf

Goals: HDMI text screen 80x25 drawn with a ROM bitmap font, later Tektronix
vectors (1024x780, scaled down); serial over USB CDC device; one hardware UART
on 3.3 V pins; a PC keyboard over USB host or Bluetooth.

Marking used in this file:
- **[checked]** read in the source named next to it (schematic text, repo file, page).
- **[unverified]** not read in a primary source; needs a check or a test on the board.

---

## 0. What the board has (from the schematic and manual)

| Item | Fact | Source |
|---|---|---|
| CPU | RP2350B, 2x Cortex-M33 or 2x Hazard3 RISC-V, 150 MHz, 520 KB SRAM | product page [checked] |
| Memory | 16 MB flash, 8 MB PSRAM | product page [checked] |
| PSRAM chip select | GPIO8 (net `GPIO8\QMI_CS1n`) | schematic text [checked] |
| HDMI/DVI | on the HSTX pins GPIO12..19; `GPIO20\HDMI_CEC`, `GPIO21\HDMI_HPD` | schematic text (GPIO12..19 show the HSTX function; HDMI_D0/D1/D2/CK nets) [checked]. The exact pin-to-lane order is not read yet [unverified] |
| USB hub | FE1.1s 4-port USB 2.0 hub, reset line `HUB_RST#` | schematic text [checked] |
| USB-C "USB-PGM1" | for programming; the manual says plugging it in with BOOT pressed "automatically disables the USB-HUB" | manual p.11 [checked] |
| USB-C "USB-PWR1" | power only | manual p.14 (move the cable back to USB-PWR1 after flashing) [checked] |
| UART0 | `GPIO0\UART0_TX`, `GPIO1\UART0_RX` | schematic text [checked] |
| UART1 | `GPIO38\UART1_TX`, `GPIO39\UART1_RX` | schematic text [checked]. Which UEXT connector carries which UART is not read yet [unverified] |
| UEXT | two connectors, 3.3 V, I2C + SPI + UART | manual p.8 [checked] |
| SD card, audio codec ES8311, PWM audio | yes | schematic, rp2350-modules README [checked] |

### What this means for USB (important)

The RP2350 has one USB controller. On this board the native USB pins (`USB_D+`/`USB_D-`)
feed the FE1.1s hub input port (the port that faces the host), and the USB-PGM1 connector is the second path to
the same pins, with the hub held off while programming. **[inferred from the schematic
text and the manual sentence; the exact switching circuit was not traced]**. A Hacker
News reader came to the same reading (https://hn.svelte.dev/item/44433222) [unverified].

Result: with the board as built, the native USB is **either** host for the 4 USB-A
ports (keyboard) **or** device on USB-PGM1 (CDC serial to a PC), not both at once.
To have both at the same time a second USB port is needed (PIO-USB on free pins, or
USB-to-serial over a UART). See section 2.

---

## 1. HDMI/DVI on the RP2350

### Sources
- HSTX example in pico-examples: https://github.com/raspberrypi/pico-examples/tree/master/hstx/dvi_out_hstx_encoder
  - `dvi_out_hstx_encoder.c` [checked]: 640x480 at 60 Hz timing (`MODE_H_ACTIVE_PIXELS 640`,
    `MODE_V_ACTIVE_LINES 480`), RGB332 framebuffer (`mountains_640x480_rgb332.h`), GPIO12..19,
    HSTX command expander + TMDS encoder fed by DMA. The CPU does not encode pixels.
- RP2350 datasheet, HSTX chapter: https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf [section number not read, unverified]
- PicoDVI / libdvi (Luke Wren): https://github.com/Wren6991/PicoDVI [checked, README]
  - BSD-3-Clause. Software TMDS (PIO + CPU, or SIO TMDS encoder on RP2350). RP2350 and
    RISC-V builds supported (`PICO_PLATFORM=rp2350` / `rp2350-riscv`).
  - On RP2040: 640x480 needs ~60 % of one core and 252 MHz system clock. No RP2350 numbers given.
  - Paul Robson's RP2350pc library uses PicoDVI as a submodule and notes it does not build
    with pico-sdk 2.2.0 (needs 2.1.1): https://github.com/paulscottrobson/rp2350-modules [checked, README]. MIT.
- Adafruit DVI HSTX (Arduino, used on Fruit Jam / Metro RP2350): https://github.com/adafruit/Adafruit-DVI-HSTX [checked, README]
  - MIT. Modes named in README: 320x240, 480x270 (pixel-doubled to the real signal). Has a text
    mode (screenshot only; columns/font not stated). Pins passed as `{ckp, d0p, d1p, d2p}`.
  - Fruit Jam guide: https://learn.adafruit.com/adafruit-fruit-jam?view=all
- pico-mposite: composite video, not HDMI. Not useful here [not looked at further].
- Hunter Adams (Cornell ECE 4760) has VGA work on RP2040/RP2350; no HDMI/HSTX code from him
  was found in this search [unverified].

### Resolutions

| Mode | Pixel clock | Bit clock (x10) | Practical? |
|---|---|---|---|
| 640x480 @60 | 25.2 MHz | 252 Mb/s | Yes. The pico-examples HSTX demo uses it [checked]. Every monitor takes it. |
| 720x400 @70 (text mode of PCs) | 28.3 MHz | 283 Mb/s | Probably, HSTX clock must be set to match [unverified, needs a test]. Gives 80x25 with a 9x16 font exactly. Some HDMI monitors do not accept 720x400 [unverified]. |
| 800x480 @60 | ~30-33 MHz | ~300-330 Mb/s | Probably, a non-standard mode on many monitors [unverified]. |
| 1280x720 @60 | 74.25 MHz | 742.5 Mb/s | Above the HSTX rate normally quoted for 150 MHz chips; would need overclocking. Not recommended [unverified]. |

80x25 with an 8x16 font = 640x400; put it centred in 640x480 (40 black lines top
and bottom), or use 720x400 with a 9x16 font.

### Memory cost (SRAM is 520 KB)

| Buffer | Size |
|---|---|
| 640x480 1 bit per pixel | 38 400 bytes |
| 640x480 2 bit (4 levels: off, dim, normal, bright) | 76 800 bytes |
| 640x480 8 bit (RGB332) | 307 200 bytes |
| 80x25 text cells (char + attribute) | 4 000 bytes, plus font ROM 4 KB (8x16x256) |

PSRAM (8 MB on QSPI CS1) is too slow to feed HSTX by DMA at the pixel rate reliably
[unverified, no measurement found]; keep the scanout buffer in SRAM. PSRAM is good for
scrollback, the Tek display list and fonts.

### Ways to draw the text screen

- **A. Text cells, glyphs made per scanline.** A routine on core 1 builds each line from
  the 4 KB cell array and the ROM font into a small line buffer (2 lines ping-pong),
  HSTX/DMA sends it. Memory: ~10 KB. CPU: one core partly busy. Most work to write.
- **B. 1-bit 640x480 framebuffer, HSTX expands bits to colour.** The terminal draws glyphs
  into the bitmap when a cell changes. Memory: 38 KB. CPU: near zero for scanout. The same
  buffer later takes Tek vectors (1024x780 scaled to 640x480 is a factor 0.615 by
  0.615). Whether the HSTX command expander can take 1 bit per pixel and map to two
  colours directly is described in the datasheet expander section [unverified, check
  `EXPAND_TMDS` field widths]; if not, use 8-bit RGB332 (307 KB) or a 2-bit buffer with
  a palette step.
- **C. 8-bit RGB332 640x480 framebuffer.** Like the pico-examples demo, no extra work.
  Memory: 307 KB of 520 KB. Leaves ~200 KB for everything else; tight with TinyUSB and stacks.

Which core: put video set-up and any per-line work on core 1, terminal, USB and UART
on core 0. With HSTX and DMA (options B and C) core 1 is almost idle and can draw Tek vectors.

---

## 2. USB: CDC device and keyboard host together

Library: TinyUSB (bundled in pico-sdk): https://github.com/hathach/tinyusb. It has a
host stack with hub and HID support and runs on the RP2040/RP2350 controller [checked
that pico-sdk ships it; per-feature RP2350 status not read, unverified].

PIO-USB: https://github.com/sekigon-gonnoc/Pico-PIO-USB [checked, README] - MIT,
host FS/LS with hub support, device FS. The repo description says RP2040/RP2350.
Example `host_hid_to_device_cdc`: native USB is CDC device, PIO-USB is HID host -
exactly the pair wanted. Needs a system clock that is a multiple of 12 MHz
(120/240 MHz) [unverified for RP2350; read the README and example before use].

Options:

- **A. Native USB as host (hub, 4 ports, keyboard). Serial to the PC over UART0 or UART1
  plus a USB-serial cable.** No CDC device. Uses the board as wired. Simple.
- **B. Native USB as host for the keyboard, PIO-USB as CDC device on two free GPIOs
  (e.g. on UEXT2) with a small USB connector wired by hand.** Both at once. PIO-USB
  device mode is less tested than host mode. Takes one PIO block and needs the 12 MHz-multiple clock.
- **C. Native USB as CDC device on USB-PGM1, keyboard through PIO-USB host on free GPIOs.**
  Same as the known example. Leaves the board's 4-port hub unused unless the hub can be
  turned on while USB-PGM1 is a device - it cannot as wired [inferred].
- **D. Switch roles at run time** (device when USB-PGM1 is plugged, host otherwise). One
  at a time only, needs to read the switching circuit first [unverified].

A keyboard behind a hub: TinyUSB host has hub support (CFG_TUH_HUB). One older RP2040
terminal said keyboards behind a hub failed (https://github.com/dhansel/TerminalUSB);
VersaTerm says it supports keyboards with built-in hubs (https://github.com/dhansel/VersaTerm).
The RP2350pc always has the FE1.1s hub in the path, so hub support is required.

---

## 3. Bluetooth (RP2350 has no radio)

- **A. CYW43439 (the chip on Pico 2 W) on SPI, BTstack from pico-sdk.** pico-sdk has
  `pico_cyw43_arch` and BTstack; BTstack has an HID host demo
  (https://github.com/bluekitchen/btstack, `example/hid_host_demo.c`) [unverified for
  this board]. No ready module with UEXT; needs a Pico 2 W pin-out copied or a small board.
  BTstack licence is free for Raspberry Pi RP2xxx chips only by agreement with Raspberry Pi
  [unverified - read the BTstack licence text in pico-sdk before shipping]. Most code,
  most work.
- **B. ESP32 (classic or S3) or ESP32-C3 module on UART, running its own firmware that
  turns a BT keyboard into bytes on the UART.** The RP2350 side is just a UART reader.
  Note: ESP32-C3 and S3 have BLE only, no classic Bluetooth; many PC Bluetooth keyboards
  are classic [unverified per keyboard]. Classic ESP32 does both. Second firmware to keep.
  Olimex sells ESP32 boards; whether there is a UEXT ESP32 Bluetooth module ready made
  is not checked [unverified].
- **C. USB Bluetooth dongle in the hub with a TinyUSB BT host driver.** TinyUSB has
  very limited Bluetooth host support [unverified]; not a real option today.
- **D. A wireless keyboard with its own USB receiver (2.4 GHz, not Bluetooth).** Works as
  a normal USB HID keyboard through the hub. No extra code. Cost: just the keyboard.

---

## 4. Toolchain and build

- pico-sdk 2.x: https://github.com/raspberrypi/pico-sdk , CMake, `PICO_BOARD` /
  `PICO_PLATFORM=rp2350` (Arm) or `rp2350-riscv` (Hazard3). RP2350B (48 GPIO) needs the
  board header to set the B package [unverified which board header; Olimex supplies none
  that was found - write `boards/olimex_rp2350pc.h` in the repo].
- Compilers: `gcc-arm-none-eabi` + `libnewlib-arm-none-eabi` (Debian/Ubuntu apt). RISC-V:
  Raspberry Pi publishes a prebuilt RISC-V GCC (used by the VS Code extension) [unverified URL].
  Use Arm: it is the default, best tested, and PicoDVI's Arm code is tuned for M33.
- picotool: https://github.com/raspberrypi/picotool - pico-sdk 2.x fetches/builds it to
  make UF2 output and sign/hash binaries [checked that picotool CI builds with the SDK; the
  exact SDK fetch behaviour unverified].
- C11: the SDK builds C11 code fine; set `CMAKE_C_STANDARD 11`.

### GitHub Actions

Pattern seen in public workflows (picotool CI, TinyUSB, 32blit):
https://pigweed.googlesource.com/third_party/github/raspberrypi/picotool/+/ac8aaeac7e7c2dfb55a277c5aa4ff6537612789d/.github/workflows/test.yml ,
https://pigweed.googlesource.com/third_party/github/32blit/32blit-sdk/+/HEAD/.github/workflows/cmake.yml

1. `ubuntu-latest`, `apt install cmake ninja-build gcc-arm-none-eabi libnewlib-arm-none-eabi build-essential`.
2. `actions/checkout` the pico-sdk at a pinned tag (e.g. 2.1.1 if PicoDVI is used, see
   section 1) with submodules; cache it with `actions/cache` keyed on the tag.
3. Optional ccache keyed on the commit.
4. `cmake -G Ninja -DPICO_SDK_PATH=... -DPICO_BOARD=...` then `ninja`.
5. On a tag: upload `build/*.uf2` with `softprops/action-gh-release` or `gh release upload`.
   An example of a nightly UF2 release:
   https://community.element14.com/technologies/code_exchange/b/blog/posts/github-automate-raspberry-pico-project-nightly-release-github-actions

Ready-made actions exist (e.g. a Docker pico-build-action,
https://awesome.ecosyste.ms/projects/github.com%2Fsamyarsadat%2Fpico-build-action) but
apt + pinned SDK is simpler to control.

---

## 5. Existing terminals on RP2040/RP2350

| Project | Video | Keyboard | Emulation | Licence | Notes |
|---|---|---|---|---|---|
| VersaTerm https://github.com/dhansel/VersaTerm | HDMI or VGA, RP2040 | PS/2 or USB (hub keyboards ok); USB port is host or CDC device | VT52/VT100/VT102 (passes vttest), PETSCII | GPL-3.0 | 80 col max, 8-pixel font, no smooth scroll. Closest match. GPL: can read ideas, cannot copy code into a non-GPL project. |
| PicoTerm https://github.com/RC2014Z80/picoterm | VGA, RP2040 | USB keyboard (OTG) | VT100, VT52, ANSI | BSD-3 | 80x30. VGA only. |
| TerminalUSB https://github.com/dhansel/TerminalUSB | VGA | USB (no hub) | ANSI | [not read] | Notes the hub problem. |
| Silicon Chip Pico Digital Video Terminal https://siliconchip.com.au/Issue/2024/March/Pico+Digital+Video+Terminal | HDMI | USB | VT100 | [unverified] | Magazine project; code link not found. |
| Silicon Chip RP2350B Computer https://www.siliconchip.com.au/Issue/SC/2025/November/RP2350B+Computer | [not read] | | | | |
| Olimex: Reload emulator https://github.com/vsladkov/reload-emulator , rp2350-modules (above) | DVI on this board | USB host through the hub | n/a | rp2350-modules MIT | Shows DVI + USB keyboard working on the RP2350pc - the best pin reference. |
| Geoff Graham's ASCII/VGA terminal (Maximite family) | VGA | PS/2 / USB | VT100 | [unverified] | Not RP2350 HDMI. |
| "pico-vt" | not found | | | | |

Lessons: 80 columns with an 8-pixel font works on RP2040 with software TMDS; hub
support must be tested; HDMI hot plug detect (GPIO21 here) lets the firmware wait
for a monitor.

---

## 6. SDL or a small platform layer

No SDL port for bare-metal RP2350 was found in this search [unverified - absence is
hard to prove]. SDL needs an OS-like layer (threads, timers, malloc, events) that pico-sdk
does not give in that shape. Options:

- **A. Small platform layer of our own** (`plat_video_*`, `plat_key_*`, `plat_serial_*`,
  `plat_time_*`) with one SDL version for the PC build and one pico-sdk version. The
  terminal core stays plain C11 and is tested on the PC.
- **B. Port a tiny SDL subset** (only the calls used). Pulls SDL's model into firmware
  for no gain.
- **C. LVGL or similar GUI library.** Large, made for touch UIs; not needed for a text
  screen and vectors.

---

## Suggestion

- Video: **HSTX with the pico-examples `dvi_out_hstx_encoder` as start**, 640x480 @60,
  80x25 with an 8x16 ROM font centred (640x400). Start with a 1-bit or 2-bit framebuffer in
  SRAM (38-77 KB) so the same buffer takes the scaled Tek picture later; try 720x400 as an
  extra mode after it works. Avoid PicoDVI here (needs sdk 2.1.1, uses CPU).
- USB: **section 2 option A first** (native host via the hub for the keyboard, serial on
  UART1 GPIO38/39), because it uses the board as wired. Add CDC device later with
  **option B** (PIO-USB device on UEXT pins) once the base works.
- Bluetooth: **option D** (2.4 GHz USB-receiver keyboard) for now; if real Bluetooth is
  needed, **option B** (classic ESP32 on the UEXT UART).
- Build: pico-sdk 2.x pinned, Arm GCC from apt, CMake + Ninja, GitHub Actions with a
  cached SDK checkout, `.uf2` attached to tagged releases.
- Code: **section 6 option A**, a small platform layer; the PC (SDL) build and the
  RP2350 build share the terminal core.

Checks to do on the board before coding past the first step:
1. Trace the USB-PGM1 / hub switching in the schematic (KiCad files) to confirm section 0.
2. Read the HDMI lane-to-GPIO order on GPIO12..19 from the schematic.
3. Confirm which UEXT carries UART1 (GPIO38/39) and which pins are free for PIO-USB.
4. Test a keyboard behind the FE1.1s with TinyUSB `host/hid_controller` or similar example.
