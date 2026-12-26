# Olimex RP2350pc - hardware facts for running ndtermx

Board revision covered: Rev A1.

## How the facts were found

Source names used below:

- MAN p.N = RP2350pc-user-manual.pdf, PDF page N.
- SCH = RP2350pc_Rev_A1.pdf. It is a single sheet, so a fact is cited by the part
  name (U3, DVI1...) and the net name printed on the sheet.
- BOM #N = kicad-RevA1/RP2350pc_Rev_A1-BOM.csv, line "Id" N. "NA(...)" in the BOM
  means the part is drawn but not fitted.
- KICAD = kicad-RevA1/RP2350pc_Rev_A1.kicad_sch. The pin-to-net lists were pulled
  out of this file with a small script (wires, labels and symbol pins joined by
  position). The results agree with the net names printed on SCH. Where the script
  left a pin unjoined, that is said below.
- DS p.N = datasheets/rp2350-datasheet.pdf, PDF page N.
- REV = Hardware-revision-changes.txt.
- PAGE = the Olimex product page (not saved; text read on 2026-12-05).

Anything not read in these files is marked **unknown**.

## Chip, flash, PSRAM

| Fact | Source |
|------|--------|
| U3 is RP2350B-A4, QFN-80 (Rev A had RP2350B) | BOM #85, REV |
| Flash U1: W25Q128JVSIQ, 16 MB (128 Mbit), on the QSPI pins, chip select QSPI_CSn (U3 pin 75) | BOM #19, KICAD net QSPI_CSn |
| A second flash footprint U9 (W25Q128JV) exists but is not fitted | BOM #45 |
| PSRAM U10: APS6404L-3SQR, SOIC-8 | BOM #44 |
| PSRAM size 8 MB: stated by Olimex; measured 9 December 2026: the chip's ID gives 8192 KB (pico-sdk psram_detect_size), all 8 MB written and read back with 0 bad bytes, 24198 KB/s write and 23344 KB/s read with the cache off at clk_sys / 2 (board_psram.c, build 20261209-224014-fa5ed9c+) | MAN p.3, PAGE, measured |
| PSRAM shares QSPI_CLK and QSPI_SD0..SD3 with the flash; its chip select is GPIO8 (net "GPIO8\QMI_CS1n", U3 pin 6, U10 pin 1) | KICAD |
| On-chip SRAM 520 KB | MAN p.3 |
| 12 MHz crystal Q1 on XIN/XOUT | BOM #64, KICAD |
| SWD header SWD1 (SWCLK, GND, SWDIO), not fitted | BOM #9, KICAD |
| Reset button RST1 on RUN, boot button BOOT1 on BOOTSEL# | KICAD |

## HDMI (DVI)

| Fact | Source |
|------|--------|
| Connector DVI1, 19-pin HDMI type A socket | BOM #10 |
| Driven straight from RP2350 GPIO12..GPIO19 (the pins the RP2350 datasheet lists as HSTX-capable, DS p.1114) | KICAD, SCH |
| Pair mapping: D0+ GPIO12, D0- GPIO13, CK+ GPIO14, CK- GPIO15, D2+ GPIO16, D2- GPIO17, D1+ GPIO18, D1- GPIO19 | KICAD nets HDMI_D0+ ... HDMI_CK- |
| Each of the 8 lines goes through a 270 ohm series resistor (R59..R66). No HDMI driver chip, no level shifter, no ESD protection part on these lines in the BOM | BOM #4, KICAD |
| DDC: HSCL (DVI1 pin 15) and HSDA (pin 16) go through BSS138 FETs FET4/FET5 to GPIO33 and GPIO32. 5 V side pull-ups R51/R52 (2.2k) to HPWR_I2C (+5V through diode D5) | KICAD, BOM #2, #31 |
| Hot plug detect: DVI1 pin 19 -> R71 -> GPIO21, R72 to GND (resistor divider, values in BOM: R71 2.2k, R72 4.7k) | KICAD, BOM #2, #16 |
| CEC: DVI1 pin 13 -> FET6 (BSS138) -> GPIO20 | KICAD |
| HDMI pin 18 (+5 V to the monitor) fed from +5V through diode D8 | KICAD |
| Whether the board sends real HDMI or only DVI signalling is up to firmware. Olimex writes "DVI/HDMI" | MAN p.3 |

## USB - the important part

| Fact | Source |
|------|--------|
| RP2350 has ONE USB 1.1 controller, full speed / low speed, "Host or Device ... under software control" | DS p.14, p.15 |
| USB hub chip U6: FE1.1s, with its own 12 MHz crystal Q2 | BOM #54, #64 |
| Four USB-A host sockets (two double stacks USB_HOST1-2 and USB_HOST3-4), all on hub ports DP1/DM1 .. DP4/DM4 | BOM #17, KICAD |
| Power for the four sockets (+5V_USB_HOST) comes through power switch U5 (CH217K), switched by the hub (PWREN#), with over-current flag OVCUR# back to the hub | KICAD, BOM #60 |
| RP2350 USB D+/D- (U3 pins 67/66) go through 27 ohm R11/R10 to nets USB_D+/USB_D-. These nets go to BOTH the hub upstream port (U6 DPU/DMU) AND the USB-C programming socket USB-PGM1 (A6/B6, A7/B7). They are wired in parallel | KICAD, BOM #11 |
| VBUS of USB-PGM1 drives the base of transistor T1; T1 collector is HUB_RST# (U6 pin 17). So when a cable with power is in USB-PGM1, the hub is held in reset | KICAD |
| Olimex says the same: "It automatically disables the USB-HUB" when a cable is in the programming socket | MAN p.11 |
| USB-PWR1 (the second USB-C socket) is power only: its D+/D- pins are not connected to anything | KICAD |
| No pins are wired as a second USB port for PIO-USB. No spare USB socket exists | KICAD (all U3 GPIOs accounted for, see GPIO table) |

What this means for ndtermx (inferred from the facts above, not tested):

- **Blocker:** USB CDC serial (RP2350 as a device on USB-PGM1) and a USB keyboard
  (RP2350 as host through the hub) can not run at the same time on the built-in
  USB. Plugging the programming cable resets the hub, and the one USB controller
  is either host or device.
- Keyboard over the hub works only with the RP2350 USB set up as a host, with no
  cable in USB-PGM1.
- A possible way round (untested idea): a PIO-USB port on two free GPIOs from a
  UEXT connector with a home-made USB socket, either for the keyboard or for CDC.
  Whether PIO-USB fits next to HSTX video, audio and PSRAM is **unknown**.

## Bluetooth / radio

There is no radio chip and no radio module socket on the board. The BOM has no
radio part (BOM, whole file). The manual mentions Bluetooth only as an Olimex UEXT
add-on module (MAN p.8). A USB Bluetooth dongle in the hub, or a UEXT Bluetooth
module, would be the only options; software support for either is **unknown**.

## Free pins for a 3.3 V UART

The RP2350 is a 3.3 V part; IOVDD pins are on +3.3V (KICAD, U3 IOVDD pins). UEXT
signals are 3.3 V (MAN p.8). There are no level shifters or series parts between
the UEXT pins and U3 (KICAD). The UART function of each pin is taken from the pin
name in the U3 symbol (SCH); check against DS GPIO function table before use.

UEXT connector pin order (both connectors): 1 = +3.3V, 2 = GND, 3..10 signals
(KICAD). Connector is a 10-pin 2.54 mm boxed header, part P-B-V-10-LF (BOM #42).

| Connector pin | GPIO | Used on board for | UART function |
|---------------|------|-------------------|---------------|
| UEXT1 pin 3 | GPIO0 | nothing else | UART0 TX |
| UEXT1 pin 4 | GPIO1 | nothing else | UART0 RX |
| UEXT1 pin 5 | GPIO3 | I2C1 SCL, 2.2k pull-up R84 | (UART0 RTS) |
| UEXT1 pin 6 | GPIO2 | I2C1 SDA, 2.2k pull-up R101 | (UART0 CTS) |
| UEXT1 pin 7 | GPIO4 | SPI0 RX | UART1 TX |
| UEXT1 pin 8 | GPIO7 | SPI0 TX | (UART1 RTS) |
| UEXT1 pin 9 | GPIO6 | SPI0 SCK | (UART1 CTS) |
| UEXT1 pin 10 | GPIO5 | SPI0 CS | UART1 RX |
| UEXT2 pin 3 | GPIO38 | nothing else | UART1 TX |
| UEXT2 pin 4 | GPIO39 | nothing else | UART1 RX |
| UEXT2 pin 5 | GPIO37 | I2C0 SCL, pull-up R85 | (UART1 RX) |
| UEXT2 pin 6 | GPIO36 | I2C0 SDA, pull-up R103 | UART1 TX |
| UEXT2 pin 7 | GPIO44 | SPI1 RX | UART0 TX |
| UEXT2 pin 8 | GPIO43 | SPI1 TX | (UART1 RTS) |
| UEXT2 pin 9 | GPIO42 | SPI1 SCK | (UART1 CTS) |
| UEXT2 pin 10 | GPIO45 | SPI1 CS | UART0 RX |
| EXT1 pin 5 (header not fitted) | GPIO40 | ADC0 | UART1 TX |
| EXT1 pin 6 (header not fitted) | GPIO41 | ADC1 / SD card detect (link R96 not fitted) | UART1 RX |

EXT1 is a 6-pin 2.54 mm header, not fitted (BOM #49): 1 = +5V, 2 = +3.3V, 3 = GND,
4 = ADC_VREF, 5 = GPIO40, 6 = GPIO41 (KICAD).

Best choices:

- **UEXT1 pins 3/4 = GPIO0/GPIO1 = UART0**, with +3.3V on pin 1 and GND on pin 2.
  Olimex labels these nets "UART0_TX"/"UART0_RX" (SCH).
- **UEXT2 pins 3/4 = GPIO38/GPIO39 = UART1**, labelled "UART1_TX"/"UART1_RX" (SCH).
- Both can be used at once (two UARTs). For the ND-120 FPGA: 3.3 V on both sides;
  connect TX to RX, RX to TX, and GND.

## Power

| Fact | Source |
|------|--------|
| USB-PWR1: USB-C socket for power. USB-PGM1: USB-C socket for programming (also gives power) | MAN p.3, p.7, p.14, BOM #66 |
| LiPo battery socket BAT1 (JST 2.0 mm), charger U2 TP4054 | MAN p.3, BOM #36, #84 |
| Power switch PWR_ON/OFF1 | MAN p.3, BOM #76 |
| U4 TPS62A02 (buck) and U7 MT3608 (boost) both take DCDC_VIN after the switch. Which rail each makes: inferred +3.3V from U4 and +5V from U7, **not checked** on SCH | KICAD, BOM #25, #58 |
| Battery and supply voltage sense: GPIO47 (BAT_SENS), GPIO46 (PWR_SENS) through divider resistors | KICAD |
| Current draw: **unknown** | - |

## SD card

| Fact | Source |
|------|--------|
| microSD socket MICRO_SD1, wired for SPI mode | BOM #33, KICAD |
| CLK = GPIO10 (via R94), CMD = GPIO11 (R93), DAT0 = GPIO24 (R97), DAT3/CS = GPIO9 (R92). DAT1, DAT2 only have pull-ups | KICAD, BOM #29, #77 |
| Second DAT0 link to GPIO9 (R98) and card-detect link to GPIO41 (R96) are not fitted | BOM #77 |

## Audio

| Fact | Source |
|------|--------|
| Codec U8 ES8311. I2S: MCLK GPIO23, SCLK GPIO30, LRCK GPIO29, DSDIN GPIO31, ASDOUT GPIO28 (through resistor array RM1) | KICAD, BOM #80 |
| Codec power regulator VR1 (AP1231-3.3V) enabled by GPIO22 | KICAD |
| Codec I2C control: wired through 33 ohm R46/R47 and probably FET2/FET3 (gates on GPIO32/GPIO33); the script did not close this link, so the exact path is **unknown** | KICAD |
| Speaker amplifier U11 PAM8003, volume GPIO34, shutdown GPIO35; speaker sockets LSPK1/RSPK1 | KICAD, BOM #78, #37 |
| PWM audio lines GPIO26 (left) and GPIO27 (right) through R48/R49 | KICAD |
| 3.5 mm Line In and headphone sockets | MAN p.3, BOM #26 |

## GPIO use, full list (all from KICAD)

GPIO0/1 UEXT1 UART0, GPIO2/3 UEXT1 I2C1, GPIO4-7 UEXT1 SPI0, GPIO8 PSRAM CS,
GPIO9-11 and GPIO24 SD card, GPIO12-19 HDMI, GPIO20 HDMI CEC, GPIO21 HDMI HPD,
GPIO22 codec power, GPIO23 codec MCLK, GPIO25 user LED (LED1), GPIO26/27 PWM audio,
GPIO28-31 codec I2S, GPIO32/33 I2C0 (HDMI DDC, codec), GPIO34/35 amplifier,
GPIO36/37 UEXT2 I2C0, GPIO38/39 UEXT2 UART1, GPIO40/41 EXT1, GPIO42-45 UEXT2 SPI1,
GPIO46/47 voltage sense.

Note: GPIO32/33 and GPIO36/37 are all named I2C0 on SCH. Whether both pairs can be
I2C0 at the same time is **unknown**; pick one in firmware.

## Open questions

1. Real PSRAM and USB hub behaviour: datasheets for APS6404L and FE1.1s were not found.
2. Codec I2C wiring (see Audio).
3. Which supply chip makes which rail (see Power).
4. Whether PIO-USB on UEXT pins can run together with HSTX video and PSRAM.
