# PC keys and the TDV 2200 keyboard

This page is written by `src/c/tools/gen-pc-keymap.mjs` from `src/shared/spec/tdv2200/pc-keymap.json`
(2026-12-11). Do not edit it: change the spec and run
`node src/c/tools/gen-pc-keymap.mjs`.

## What it is

Each row says which key of the TDV 4580 keyboard (its grid position, for example G1) a PC key
presses. Ronny decided the map on 2026-12-07: "RetroCore's map + nd-120's Alt keys".

PC Shift and Ctrl are the 4580's Shift and Ctrl on every mapped key (RetroCore Tdv4580Keyboard: modifiers pass through). Alt is used only by the nd-120 Alt+letter keys.

## Who uses it

The same table is used by all programs, so a PC key presses the same TDV key everywhere:

| Program | Where the table is | Read by |
|---|---|---|
| C library (ndtermx on the PC, ndterm on the RP2350pc board) | `src/c/shared/terminal/keys_pc_map.c` | `rt_keys_find_host`, `rt_keys_find_alt`, `rt_keys_find_ctrl` in `src/c/shared/terminal/keys.c` |
| Web terminal | `src/web/shared/keyboard/PcKeymap.ts` | `TDV2200KeyRegistry.ts` |

A PC key that is not in the table keeps the TDV key the key table itself names
(`RtKeyInfo.host` in `src/c/shared/terminal/keys_table.c`, the `vk` of `reg()` on the web).

Besides the table, Alt+1 to Alt+8 and Alt+F1 to Alt+F8 press the PUSH keys P1 to P8
(G1 to G8).

## Changing the Alt keys

All programs have the same map at start, and all let a user give an Alt key another TDV key
(Ronny, 9 December 2026). The keys that can be changed are Alt with every letter A-Z, and Alt
with Backspace, Delete, PageUp and PageDown; the list is `src/c/shared/terminal/keymap.c` in C and
`src/web/shared/keyboard/AltKeymap.ts` on the web, and `src/c/tests/test_keys.c` checks they are the same.
A setting names the key and the TDV key (grid position or key name), or `none`:

    alt.H = G53
    alt.S = none

| Program | Where |
|---|---|
| ndtermx | the settings file, and the Alt keys page of the F12 menu |
| RP2350pc board | the Alt keys page of the F12 menu, kept in flash |
| Web terminal | option `altKeys: {'alt.H': 'G53'}` or `term.setAltKeys(...)`; the demo page has an "Alt keys" box, kept in the browser |

## Exceptions, decided by Ronny

- **F12 (2026-12-09):** the map gives F12 to SLUTT (G54). ndtermx and the board keep F12 for
  their own menu, so there F12 opens the menu; SLUTT is still on End and on Alt+X. The table
  keeps the row, for programs with no menu of their own.
- **Windows key (2026-12-09):** Owner's decision 2026-12-09: LWin = FUNK (G51) is for terminals with no operating system under them only: the nd-120 FPGA terminal and ndterm on the RP2350 PC. A program that runs under Windows, macOS or Linux (RetroCore, RetroTerm) does not use the Windows key and leaves it to the operating system. RetroTerm sends FUNK on Alt+U (the nd-120 Alt key); RetroCore's 4580 model has no Alt keys yet (Tdv4580Keyboard), so it has no PC key for FUNK. The web table leaves the row out; in the
  C library the row works only after `rt_keys_set_windows_key(true)`, which the board calls
  (`src/c/ndtermx-rp2350pc/usb_keyboard.c`) and ndtermx does not.

## Plain keys

| PC key | TDV key | Legend |
|---|---|---|
| Back | E14 | Del |
| Tab | A49 | TABRight |
| Return/Enter | C13 | CartridgeReturn |
| Pause | G14 | LOKAL |
| Escape | G0 | ESC |
| Space | A5 | Space |
| PageUp/Prior | D47 | RollUp RollLeft |
| PageDown/Next | D49 | RollDown RollRight |
| End | G54 | SLUTT [BREAK] |
| Home | B48 | Home |
| Left | B47 | Left |
| Up | C48 | Up |
| Right | B49 | Right |
| Down | A48 | Down |
| Delete | E14 | Del |
| D0 | E10 | 0 = |
| D1 | E1 | 1 ! |
| D2 | E2 | 2 " |
| D3 | E3 | 3 # |
| D4 | E4 | 4 $ |
| D5 | E5 | 5 % |
| D6 | E6 | 6 & |
| D7 | E7 | 7 / |
| D8 | E8 | 8 ( |
| D9 | E9 | 9 ) |
| A | C1 | A |
| B | B5 | B |
| C | B3 | C |
| D | C3 | D |
| E | D3 | E |
| F | C4 | F |
| G | C5 | G |
| H | C6 | H |
| I | D8 | I |
| J | C7 | J |
| K | C8 | K |
| L | C9 | L |
| M | B7 | M |
| N | B6 | N |
| O | D9 | O |
| P | D10 | P |
| Q | D1 | Q |
| R | D4 | R |
| S | C2 | S |
| T | D5 | T |
| U | D7 | U |
| V | B4 | V |
| W | D2 | W |
| X | B2 | X |
| Y | D6 | Y |
| Z | B1 | Z |
| NumPad0 | A51 | 0 (np) |
| NumPad1 | B51 | 1 (np) |
| NumPad2 | B52 | 2 (np) |
| NumPad3 | B53 | 3 (np) |
| NumPad4 | C51 | 4 (np) |
| NumPad5 | C52 | 5 (np) |
| NumPad6 | C53 | 6 (np) |
| NumPad7 | D51 | 7 (np) |
| NumPad8 | D52 | 8 (np) |
| NumPad9 | D53 | 9 (np) |
| Subtract | C54 | - (np) |
| Decimal | A53 | . (np) |
| NumPadEnter | B54 | ENTER (np) |
| F1 | G1 | P1 |
| F2 | G2 | P2 |
| F3 | G3 | P3 |
| F4 | G4 | P4 |
| F5 | G5 | P5 |
| F6 | G6 | P6 |
| F7 | G7 | P7 |
| F8 | G8 | P8 |
| F11 | G53 | HJELP [MODE] |
| F12 | G54 | SLUTT [BREAK] |
| OemPlus | E11 | + ? |
| OemComma | B8 | , ; |
| OemMinus | B10 | - _ |
| OemPeriod | B9 | . : |
| NordicAA | D11 | Å |
| NordicAE | C11 | Æ |
| NordicOE | C10 | Ø |
| NordicDiaeresis | D12 | ^ ~ |
| NordicAposAsterisk | C12 | ' * |
| NordicPipeSection | E12 | @ ` |
| NordicLessGreater | B0 | < > |
| CapsLock | E0 | CAPS |
| Scroll | C0 | LOCK |
| F9 | G53 | HJELP [MODE] |
| F10 | G51 | FUNK [STOP PRINT] |
| LWin | G51 | FUNK [STOP PRINT] |
| Insert | D99 | EKSP INNS |

## Alt keys

| PC key | TDV key | Legend |
|---|---|---|
| Alt+S | G47 | STRYK |
| Alt+A | D48 | ANGRE |
| Alt+M | G9 | MERK |
| Alt+F | G10 | FELT |
| Alt+V | G11 | AVSN |
| Alt+N | G12 | SETN |
| Alt+O | G13 | ORD |
| Alt+J | E48 | JUST |
| Alt+K | G48 | KOPI |
| Alt+Y | G49 | FLYTT |
| Alt+P | G52 | SKRIV [START PRINT] |
| Alt+U | G51 | FUNK [STOP PRINT] |
| Alt+H | G53 | HJELP [MODE] |
| Alt+X | G54 | SLUTT [BREAK] |
| Alt+I | D99 | EKSP INNS |
| Alt+T | A49 | TABRight |
| Alt+R | A47 | TABLeft |
| Alt+G | C49 | FieldRight |
| Alt+D | C47 | FieldLeft |
| Alt+E | E13 | NewParagraph |
| Alt+B | E47 | << >> |
| Alt+C | E49 | <> >< |
| Alt+W | F48 | (... ...) |
| Alt+Q | F49 | /aaa aaa |
| Alt+Z | C99 | Squiggle |

## Ctrl

Owner's decision 2026-12-11: PC Tab is tab right (A49, the same key as Alt+T): NOTIS-BG moves to the next form field only on A49. Ctrl+Tab is the TAB key left of Q (F47, TAB+ TAB-, which NOTIS-WP uses to set and remove tab stops) and is sent without the 4580's Ctrl. Until then (owner 2026-12-06) PC Tab was F47.

- Ctrl+F11 presses G53 (HJELP [MODE])
- Ctrl+Tab presses F47 (TAB+ TAB-)
