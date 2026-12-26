# RP2350pc - downloaded documents

All files fetched with curl on 2026-12-05. Paths are relative to this folder.

## Board documents (Olimex)

| File | Source URL | What it is |
|------|-----------|------------|
| RP2350pc-user-manual.pdf | https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/resources/RP2350pc-user-manual.pdf | User manual, Rev 1.0 June 2025, 15 pages |
| RP2350pc_Rev_A1.pdf | https://raw.githubusercontent.com/OLIMEX/RP2350pc/main/HARDWARE/RP2350pc-Rev.A1/RP2350pc_Rev_A1.pdf | Schematic, board revision A1, one sheet |
| EU-DOC-RP2350pc.pdf | https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/resources/EU-DOC-RP2350pc.pdf | EU declaration of conformity |
| UKCA-RP2350pc.pdf | https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/resources/UKCA-RP2350pc.pdf | UK declaration of conformity |
| Hardware-revision-changes.txt | https://raw.githubusercontent.com/OLIMEX/RP2350pc/main/HARDWARE/Hardware-revision-changes.txt | Rev A to Rev A1 change list (U3 changed to RP2350B-A4) |
| kicad-RevA1/RP2350pc_Rev_A1.kicad_sch | https://raw.githubusercontent.com/OLIMEX/RP2350pc/main/HARDWARE/RP2350pc-Rev.A1/RP2350pc_Rev_A1.kicad_sch | KiCad schematic source, Rev A1 |
| kicad-RevA1/RP2350pc_Rev_A1.kicad_pro | https://raw.githubusercontent.com/OLIMEX/RP2350pc/main/HARDWARE/RP2350pc-Rev.A1/RP2350pc_Rev_A1.kicad_pro | KiCad project file, Rev A1 |
| kicad-RevA1/RP2350pc_Rev_A1-BOM.csv | https://raw.githubusercontent.com/OLIMEX/RP2350pc/main/HARDWARE/RP2350pc-Rev.A1/RP2350pc_Rev_A1-BOM.csv | Bill of materials, Rev A1 ("NA" = part not fitted) |

Not downloaded from the GitHub repo: the .kicad_pcb board file, Gerbers, 3D models,
the Rev A files, and DOCUMETS/ (photos and the .odt source of the same manual).

## Chip datasheets (datasheets/)

The product page links none of these. They were picked from the part numbers in the BOM.

| File | Source URL | What it is |
|------|-----------|------------|
| datasheets/rp2350-datasheet.pdf | https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf | RP2350 microcontroller datasheet (U3) |
| datasheets/hardware-design-with-rp2350.pdf | https://datasheets.raspberrypi.com/rp2350/hardware-design-with-rp2350.pdf | Raspberry Pi guide to board design with RP2350 |
| datasheets/W25Q128JV.pdf | https://www.pjrc.com/teensy/W25Q128JV.pdf | Winbond 16 MB SPI flash (U1; U9 not fitted). Mirror copy, not from Winbond |
| datasheets/tps62a02.pdf | https://www.ti.com/lit/ds/symlink/tps62a02.pdf | TI buck converter (U4) |
| datasheets/MT3608.pdf | https://www.olimex.com/Products/Components/IC/MT3608/resources/MT3608.pdf | Boost converter (U7) |
| datasheets/PAM8003.pdf | https://www.diodes.com/assets/Datasheets/PAM8003.pdf | Stereo speaker amplifier (U11) |
| datasheets/bss138-d.pdf | https://www.onsemi.com/pdf/datasheet/bss138-d.pdf | N-channel MOSFET (FET2..FET6, level shifting) |
| datasheets/irlml6402pbf.pdf | https://www.infineon.com/dgdl/irlml6402pbf.pdf?fileId=5546d462533600a401535668c9822638 | P-channel MOSFET (FET1) |

Tried and NOT found (no working URL): APS6404L-3SQR PSRAM (U10), FE1.1s USB hub (U6),
ES8311 audio codec (U8), CH217K USB power switch (U5), TP4054 LiPo charger (U2),
AP1231 regulator (VR1), LMUN2111 / LMUN2235 transistors (T1..T4).

## Repositories and links (not cloned)

| URL | What it is |
|-----|-----------|
| https://github.com/OLIMEX/RP2350pc | Olimex repo: HARDWARE (KiCad Rev A, Rev A1), DOCUMETS (manual). No firmware in it. A GitHub search for RP2350pc under OLIMEX found only this repo. |
| https://github.com/vsladkov/reload-emulator | Reload emulator (Apple II, Oric...), linked from the product page |
| https://github.com/paulscottrobson/rp2350-modules | Paul Robson RP2350pc API / "BIOS" work, linked from the product page |
| https://www.olimex.com/Products/RaspberryPi/PICO/RP2350pc/ | Product page |
