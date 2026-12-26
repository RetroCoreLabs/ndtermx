# Connecting the Raspberry Pi Debug Probe to the RP2350pc

Two ways, from easy to more work:

| | What it gives | Board work | Probe port |
|---|---|---|---|
| **Part 1: serial on UEXT1** | Every line the program writes (status, `usb:` lines, FAULT and PANIC reports) on the PC, as it happens | None: 3 wires | **U** |
| **Part 2: SWD on SWD1** | Load programs without BOOT1/RST1, stop the CPU, see where it is, step, read memory | Solder a 3-pin header | **D** |

Both can be connected at the same time.

Sources: Olimex's RP2350pc repository (github.com/OLIMEX/RP2350pc, board layout
`HARDWARE/RP2350pc-Rev.A1/RP2350pc_Rev_A1.kicad_pcb`), the RP2350pc user manual (`RP2350pc-user-manual.pdf` in this folder, pages 7 and 9), the
RP2350pc Rev A1 schematic (`RP2350pc_Rev_A1.pdf`, block "RP2350B PGM/DBG"), the parts list
(`kicad-RevA1/RP2350pc_Rev_A1-BOM.csv`, line 9), and Raspberry Pi's Debug Probe documentation
(github.com/raspberrypi/documentation, `documentation/asciidoc/microcontrollers/debug-probe/`).

---

## The Debug Probe

![The Raspberry Pi Debug Probe](images/debug-probe-raspberrypi.png)

*Picture: Raspberry Pi Ltd, from the Debug Probe documentation, licence CC BY-SA 4.0.*

From the Raspberry Pi documentation:

- The probe has two 3-pin connectors: **"U"** is the serial port (UART) and **"D"** is the debug
  port (SWD) (`getting-started.adoc`: "The Debug Probe "D" port to Pico H SWD JST-SH connector",
  "The Debug Probe "U" port ...").
- "The probe operates at 3.3V nominal I/O voltage." The RP2350pc runs at 3.3 V too (UEXT1 pin 1 is
  +3.3V, manual page 9).
- The cables that end in 0.1-inch header pins (one with female ends, one with male ends) have
  these colours (`introduction.adoc`):

  | Wire | On the U port (serial) | On the D port (SWD) |
  |---|---|---|
  | **Orange** | TX: **out of** the probe | SC (SWCLK): out of the probe |
  | **Black** | GND | GND |
  | **Yellow** | RX: **into** the probe | SD (SWDIO): both ways |

- Warning from the same page: "ensure a common reference before connecting signal lines. Either
  remove power from the target or connect GND between the target and the Raspberry Pi Debug Probe
  first". So: **connect the black wire first**, or do all the wiring with the board switched off.
- The documentation does not say that the probe powers the target. The RP2350pc keeps its own
  power through its USB-C cable.

On the PC, the probe shows up as `USB\VID_2E8A&PID_000C` with a serial port (on this PC: COM8).
The RP2350pc board itself is a different device (`PID_0009` when its own USB serial is on).

---

## Where UEXT1 and SWD1 are

![RP2350pc with UEXT1 and SWD1 marked](images/debug-board-places.png)

*Board picture from the RP2350pc user manual, page 7; boxes added.*

- **UEXT1** (blue box): the upper of the two black 10-pin connectors at the right edge.
- **SWD1** (orange box): a row of 3 empty holes, just right of the 6-hole row marked EXT1, beside
  the ON-OFF switch. Not fitted at the factory (parts list line 9: `SWD1 ... NA(HN1x3)`; "NA"
  means not fitted).

---

## Part 1: serial on UEXT1 (no soldering)

### The pins

![UEXT1 pins, from the schematic](images/debug-uext1-pins.png)

*From the RP2350pc user manual, page 9.*

| UEXT1 pin | Signal | Connect to |
|---|---|---|
| 1 | +3.3V | **nothing** |
| 2 | GND | probe **black** |
| 3 | GPIO0 = UART0 TX (board sends) | probe **yellow** (probe RX) |
| 4 | GPIO1 = UART0 RX (board receives) | probe **orange** (probe TX) |
| 5 to 10 | I2C and SPI | nothing |

Send goes to receive: the board's TX (pin 3) goes to the probe's RX (yellow), the probe's TX
(orange) goes to the board's RX (pin 4).

### Finding pin 1 on the connector

From Olimex's board layout (`RP2350pc_Rev_A1.kicad_pcb` in Olimex's RP2350pc repository; not in
this folder): a **"1" and a "2" are printed on the board** at the **upper end** of UEXT1 (the end
towards the audio sockets). Pin 1 is in the **inner column** (towards the middle of the board),
pin 2 next to it in the **outer column** (at the board edge). The pins are 2.54 mm apart.

To be sure before connecting, check with a multimeter:

1. In the schematic the pins pair up across the connector: 1 and 2, 3 and 4, and so on, so pins
   1 and 2 are the pair at one **short end** of the connector.
2. Switch the board on. Measure DC volts across the pair at one short end, then across the pair
   at the other end.
3. The pair that reads **3.3 V** is pins 1 and 2. With the red lead on the pin that gives +3.3 V,
   the red lead is on **pin 1** and the black lead is on **pin 2 (GND)**.
4. Pin 3 is next to pin 1; pin 4 is next to pin 2.

### Wiring

Use the cable with **female** 0.1-inch ends; they push onto the connector pins.

1. Switch the board off.
2. Plug the cable into the probe's **U** port.
3. Black to UEXT1 pin 2, yellow to pin 3, orange to pin 4. Pin 1 stays free.
4. Plug the probe into the PC, then switch the board on.

### Reading it

Open the probe's serial port (COM8 on this PC) at **115200 bit/s, 8 data bits, no parity, 1 stop
bit**. 115200 is the pico-sdk default (`hardware/uart.h`: `PICO_DEFAULT_UART_BAUD_RATE 115200`);
the board header (`src/c/ndtermx-rp2350pc/boards/olimex_rp2350pc.h`) does not change it and sets UART0
on GPIO0/GPIO1.

Any terminal program works (PuTTY, Tera Term, or the Arduino serial monitor). Every 2 seconds the
board writes its status (frame rate, keyboards, adapter); every `usb:` line and every FAULT or
PANIC report appears as it happens, also when the screen is black.

---

## Part 2: SWD on SWD1 (soldering)

### The pins

![SWD1 in the schematic](images/debug-swd1-schematic.png)

*From the RP2350pc Rev A1 schematic, block "RP2350B PGM/DBG"; the red cross marks a part that
is not fitted.*

| SWD1 pin | Signal | Connect to |
|---|---|---|
| 1 | SWCLK | probe **orange** (SC) |
| 2 | GND | probe **black** |
| 3 | SWDIO | probe **yellow** (SD) |

### Where pin 1 is

![SWD1 close-up](images/debug-swd1-closeup.png)

*Enlarged from the board picture in the RP2350pc user manual, page 7; box added.*

A **"1"** is printed beside the top hole of SWD1 (towards the HDMI connector), so the top hole is
pin 1, the middle hole GND, the bottom hole SWDIO. Olimex's board layout agrees: pin 1 is the
square pad, at the top end. SWCLK and SWDIO go to no other connector, so SWD1 is the only way to
debug the chip.

### What is needed

- A straight 3-pin male header, 0.1 inch (2.54 mm) pitch. Olimex's board layout
  (`RP2350pc_Rev_A1.kicad_pcb`, footprint `HN1x3`) puts the three holes 2.54 mm apart, pads
  1.778 mm across, pin 1 a square pad.
- A soldering iron, thin solder.

### Soldering

1. Unplug every cable from the board (both USB-C, HDMI, USB-A) and switch it off.
2. Push the header's short pins into the SWD1 holes from the top side (the side with the parts),
   long pins up.
3. Turn the board over, resting on the header so it stays straight. Solder **one** pin first.
4. Check the header stands straight; if not, warm that one joint and straighten it.
5. Solder the other two pins. Each joint should be a small shiny cone round the pin, not a ball,
   and no solder between pins.
6. With a multimeter on continuity, board still unplugged: the middle pin (pin 2) should beep to
   UEXT1 pin 2 (GND), and pin 1 must **not** beep to pin 2 or pin 3.

### Wiring

Use the cable with **female** 0.1-inch ends.

1. Board off. Plug the cable into the probe's **D** port.
2. Black to SWD1 pin 2 (middle) first, then orange to pin 1 (top), yellow to pin 3 (bottom).
3. Plug the probe into the PC, then switch the board on with its own USB-C power.

### Software (already on this PC)

The Raspberry Pi Pico extension for VS Code has installed OpenOCD with RP2350 support and GDB, in
the user's folder:

| Program | Where (`%USERPROFILE%` is the Windows user folder) |
|---|---|
| OpenOCD | `%USERPROFILE%\.pico-sdk\openocd\0.12.0+dev\openocd.exe`, with `scripts\target\rp2350.cfg` |
| GDB | `%USERPROFILE%\.pico-sdk\toolchain\15_2_Rel1\bin\arm-none-eabi-gdb.exe` |

The OpenOCD command is the one from the Raspberry Pi documentation (`swd-connection.adoc`), with
`target/rp2350.cfg` in place of `target/rp2040.cfg`. In a Windows command window:

```bat
cd /d "%USERPROFILE%\.pico-sdk\openocd\0.12.0+dev"
openocd -s scripts -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000"
```

When it works, OpenOCD reports the chip it found and waits for GDB on port 3333 (the port the
Raspberry Pi documentation connects GDB to). This has not been tried on this board yet.

**Load a program without BOOT1/RST1** (the `.elf` file from `make c-rp2350pc`,
`src/c/build-rp2350pc/ndtermx_rp2350pc.elf`, copied to a Windows folder):

```bat
openocd -s scripts -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" -c "program ndtermx_rp2350pc.elf verify reset exit"
```

**Stop the program and see where it is**, in a second command window, with OpenOCD from the first
command still running:

```bat
"%USERPROFILE%\.pico-sdk\toolchain\15_2_Rel1\bin\arm-none-eabi-gdb.exe" ndtermx_rp2350pc.elf
(gdb) target extended-remote localhost:3333
(gdb) monitor halt
(gdb) bt
(gdb) info registers
(gdb) continue
```

`bt` names the function the CPU is in and the functions that called it; this is how a hang
inside the USB code is found. The `.elf` must be the one built from the same source as the
program on the board.

### Notes

- The RUN (reset) line goes only to the reset button RST1; it is on no header, so the probe's
  reset wire is not used. SWD resets the chip by itself (`program ... reset`).
- OpenOCD can not work over the serial pins: the chip's debug unit is reached only through SWD.
  The serial wires carry only what the program writes.

- The program's watchdog (2 seconds, `src/c/ndtermx-rp2350pc/main.c`) is paused while the debugger has
  the CPU stopped (`watchdog_enable(2000u, true)`: the second argument pauses it on debug), so a
  stop in GDB does not restart the board.
- HDMI runs on core 1 (`src/c/ndtermx-rp2350pc/hdmi.c`). If the stop in GDB also stops core 1, the
  picture stops too and the monitor may show "no signal" until `continue`. Whether
  `target/rp2350.cfg` stops one core or both has not been checked.
