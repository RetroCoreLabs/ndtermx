# ndtermx for the Olimex RP2350pc: the board build

Design and board facts: `docs/c/rp2350pc/README.md`. Loading the .uf2 onto the board: `docs/c/rp2350pc/flashing.md`. Plan: `src/c/PLAN.md`, phase 9.

## What the build needs

- The pico-sdk at the version in `pico-sdk-version.txt` (one line, a release tag of
  https://github.com/raspberrypi/pico-sdk). The local build finds it through the environment
  variable `PICO_SDK_PATH` and refuses another version; the GitHub release job clones the same
  tag. To get it:

      git clone --branch $(cat src/c/ndtermx-rp2350pc/pico-sdk-version.txt) \
          https://github.com/raspberrypi/pico-sdk.git <folder>
      git -C <folder> submodule update --init
      export PICO_SDK_PATH=<folder>

- The Arm compiler: `sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi` on Debian and
  Ubuntu.

Build: `make c-rp2350pc` in the main folder gives `src/c/build-rp2350pc/ndtermx_rp2350pc.uf2`. What the program does: `docs/ndtermx-rp2350pc.md`.

## Debug build and clean build

`make c-rp2350pc` is the debug build (CMake option `RP2350PC_DEBUG`, on by default).
`make c-rp2350pc RP2350PC_DEBUG=0` is the clean build: none of the items below is compiled in
(`#if RP2350PC_DEBUG` in the code, `debug_log.h`). Both use the same build folder, so the last
`make` decides which one `src/c/build-rp2350pc/ndtermx_rp2350pc.uf2` is.

What the debug build adds:

- The log (`debug_log.c`): each line has a time, a category (main, fault, usb, line, key,
  store, hdmi) and a level letter (E W I D T). Lines go to UART0, and to RTT on the SWD wires
  (`pico_enable_stdio_rtt`, readable with OpenOCD's `rtt` commands through the debug probe).
- The lines are kept in an 8 KB ring in RAM that a restart does not clear, so the lines before a
  crash or a watchdog restart are not lost.
- With a USB stick in one of the four USB-A sockets (keyboard build only): the log is added to
  `LOG.TXT` twice a second, and **Ctrl+Alt+S** saves the screen as `SHOT0001.BMP`,
  `SHOT0002.BMP` and so on. The stick must be FAT12, FAT16, FAT32 or exFAT (NTFS is refused,
  `ffconf.h`), with 512-byte blocks. FatFs is fetched by the build at the commit in
  `fatfs-version.txt`.
- **Ctrl+Alt+T** switches tracing on and off: every key and every byte on the serial line.
- The status every 2 seconds (clock, HDMI frames and FIFO, the slowest pass of the main loop,
  USB devices) in the log, and the status band under the terminal picture.
- TinyUSB's own messages: `cmake -DRP2350PC_TUSB_DEBUG=1` (0 to 3, default 0).

## Loading a build and reading a crash

Over the USB cable alone, no buttons: open the board's USB serial port (VID 2E8A, PID 0009) at
1200 baud and close it; the board goes to its boot loader and the `RP2350` drive appears (the
open may report an error and still work: wait for the drive). Copy
`src/c/build-rp2350pc/ndtermx_rp2350pc.uf2` to that drive; the board starts the new program.
`src/c/tools/rp2350pc_log.py --seconds 8 --file rp2350pc.log` then reads the log; its line
`build <id>` must be the id in `src/c/build-rp2350pc/build_id.txt`, or the load did not happen.

Every build has an id (time and commit, `+` when built with changes not committed:
`build_id.cmake`), shown at start, logged, and kept in the fault record. Every build keeps its
ELF and map as `src/c/build-rp2350pc/elf/ndtermx_rp2350pc-<id>.elf` (`keep_elf.cmake`).
`src/c/tools/rp2350pc_fault.sh [log]` looks up pc and lr of each logged
`FAULT before restart: ... build <id>` line in the ELF of the build that crashed.

## Tektronix pictures

`plot NAME.PLT` (board command, from the PC as `--send` or in the Win+E command window) draws a
plain Tektronix file from the USB stick in TDV 2200 graphics mode; `plot NAME.PLT 9600` draws it as
slowly as a 9600 baud line would bring it. Pictures made here, and links to old plot files on the
internet, are listed in `src/shared/assets/tek/README.md`; `src/c/tools/model_to_plt.py` makes new ones from
STL, OBJ, GeoJSON or PDB files.
