# Loading a program (firmware) onto the Olimex RP2350pc

Source of every step: the Olimex user manual `RP2350pc-user-manual.pdf` in this folder,
page 11 ("USB-C programming connector") and page 14 ("Programming RP2350pc"), and the board
schematic (`kicad-RevA1/`, see `hardware.md`, section "USB").

## The parts on the board you need

| Part | Name on board | What it does |
|---|---|---|
| USB-C socket for programming | USB-PGM1 | Data AND power. Wired straight to the RP2350's USB pins. The ONLY socket a computer can talk to. A cable here also switches off the four USB-A sockets (the hub is held in reset). |
| USB-C socket for power | USB-PWR1 | Power only. Its data pins are not connected, so a computer sees nothing through it. |
| Boot button | BOOT1 | Held while the power comes on: the RP2350 starts its built-in loader instead of the program. In the manual's board picture (page 8) it is near UEXT2 and the SD card slot, the other side from USB-PGM1. |
| Reset button | RST1 | Restarts the chip. |
| Power switch | PWR_ON/OFF1 | Switches the board's power on and off. |

The file to load is a `.uf2` file. It is in `ndtermx-rp2350pc.zip` on the release page,
https://github.com/RetroCoreLabs/ndtermx/releases/latest. Your own build is made with
`PICO_SDK_PATH=<pico-sdk folder> make c-rp2350pc` in the main folder of the repository and ends up
in `src/c/build-rp2350pc/ndtermx_rp2350pc.uf2`.

## Steps

You need a cable from the computer (USB-A or USB-C) to USB-C.

1. Switch the board OFF with PWR_ON/OFF1.
2. Take any cable out of USB-PWR1. Put the cable from the computer into **USB-PGM1**.
3. Hold down **BOOT1**.
4. Switch the board ON with PWR_ON/OFF1, still holding BOOT1.
5. Let go of BOOT1.
6. A new drive appears on the computer, named `RP2350` (the RP2350 boot ROM's default volume
   label, `datasheets/rp2350-datasheet.pdf` section 5.7; the Olimex manual says `RPI-RP2`, the
   name the older RP2040 used). It holds a file `INFO_UF2.TXT`.
7. Copy the `.uf2` file onto that drive. When the copy is finished the drive disappears by itself
   and the board starts the new program.
8. To run from the power socket instead: switch OFF, move the cable from USB-PGM1 to USB-PWR1,
   switch ON. (Needed for the USB keyboard: with a cable in USB-PGM1 the USB-A sockets are off.)

On Windows with WSL: the drive shows up in Windows (for example `F:\`), not in WSL. Copy from
Windows, or from WSL with the drive's letter: `cp src/c/build-rp2350pc/ndtermx_rp2350pc.uf2 /mnt/f/`
once the drive is mounted in WSL (`sudo mount -t drvfs F: /mnt/f`).

## Instead of switching the power: BOOT1 and RST1

With the board already ON and the cable in USB-PGM1: hold BOOT1, press and let go of RST1, then
let go of BOOT1. The RP2350 restarts into the same loader: the boot button pulls QSPI_SS low,
and a reset by the RUN pin then starts BOOTSEL mode (`datasheets/hardware-design-with-rp2350.pdf`;
on this board RST1 is on RUN and BOOT1 on BOOTSEL#, `hardware.md`). The Olimex manual only gives
the power-switch way.

## Without the buttons: the 1200 baud reset

A program built with the pico-sdk's USB serial (the ndtermx build is) restarts the board into the
loader when its COM port is opened at 1200 baud and closed again (tried on the board,
6 December 2026; Windows reports an error on opening, the drive appears anyway). From
PowerShell, with the board's COM port:

    $p = New-Object System.IO.Ports.SerialPort COM25,1200; try { $p.Open(); $p.Close() } catch {}

A program without USB serial (for example a test program) needs BOOT1 and RST1 once.

## What you see when it runs

The terminal comes up on the HDMI monitor with a status line at the bottom, and the user LED1 on GPIO25
blinks: slow (once a second) = running, fast = no room for the terminal. The USB keyboard works when
USB-PGM1 is empty. F12 opens the menu; its row Line chooses the serial line to the host.

## If no drive appears

- Check the cable is in USB-PGM1, not USB-PWR1.
- Some USB-C cables carry power only; try another cable.
- BOOT1 must be held while the power comes on (or while RST1 is let go), not pressed after.
