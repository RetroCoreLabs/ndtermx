# Changelog

## Unreleased

### Changed

- The folders of the repository: the C side is in `src/c/`, the web library in `src/web/`, what both use in
  `src/shared/`, and all pages in `docs/`. A project that builds the C library from this repository uses
  `add_subdirectory(<ndtermx>/src/c)`; the web library is built in `src/web/`, with its files in `src/web/dist/`

### Features

- Web library: a new terminal type `nd1200`, the TDV 2200 plus the rectangle, work area, protected area and scroll region
  commands of the ND-1200. The type `tdv2200` ignores those now, as the original terminal does; a program
  that uses them must choose `nd1200`
- ndtermx: the TDV 2200's screen has its true shape, near 4:3 as the VT100's: a dot is shown 4 high for
  3 wide, measured in two NOTIS-BG pictures (a round pie came out flat before). Dots have the same size
  all over the window at any window size, and the window starts at 984 x 778 in place of 1280 x 756
- C library: `rt_cell_unicode` gives the Unicode character of the TDV sets 2 and 3, and `rt_screen_text`
  the text of a screen or of its marked part as UTF-8
- C library: `ctest` compares the 472 byte streams with the C# emulators too (`parity_csharp`); the
  differences are named in `src/c/tests/known-differences-csharp.txt`
- `make c`, `c-test`, `c-release`, `c-sanitize` and `c-clean` build the C library; the C tests run in CI
- C library: `rt_render_paint` takes the marked text, the time and the list of drawn parts in one
  `RtPaint` struct (5 parameters instead of 8); callers must be changed
- C library: no public function crashes on a NULL pointer; the headers say what each one gives then, and
  `ctest` calls all of them with NULL (`arguments`)
- C library: `ctest` compares 10205 answers of the keyboard tables with the C# emulator (`keys_csharp`)
- C terminal library in `src/c/`: TDV2200 and VT100 emulation as a C11 library with no drawing and no
  operating system, compared with the TypeScript emulators by `ctest`
- C library: the TDV2200 and VT100 fonts as C tables, and `rt_render.h`, which draws a screen into pixels in
  memory the caller gives; `rt_vk_render.h` draws the screen keyboard the same way; `rt_dump` writes both
  as pictures, which `ctest` compares with the TypeScript renderer; example windows for SDL 2 and SDL 3
- C library: insert and delete line go to column 1, a VT100 answers `CSI > c`, and a typed character
  without a 7-bit code is sent in the encoding of the line, as the C# emulator

### Fixes

- TDV 2200 in ndterm, ndtermx and the web library: `ESC n` and `ESC o` do nothing, as on the original
  terminal; before, the text after them came in another character set. The ND-1200 type keeps them, and in
  the C library SI now ends them there too
- Web library: a double-width row is drawn with each character two places wide; the letters stood on top of
  each other before. The cursor and a mouse click follow. `BitmapFontRenderer.drawCharacter` takes the full
  width of a wide character as its cell width
- Web demo page: 25 rows for the TDV 2200 and the ND-1200, as the terminal has; 24 before
- Web library, TDV 2200: it now does what the original terminal's ROM program does, checked against the 653
  measured byte sequences of `src/shared/spec/tdv2200/host-sequences.json` (five differ on purpose, each named in the
  test). Among the changes: insert and delete line keep the cursor's column; Vertical Editing Mode, the
  privacy message, attribute marks, Extended Control off; no wrap at the end of a line unless mode 36 is on;
  a place off the screen is ignored; a tab stop in every column; no bold or colour; no answer to `CSI c`,
  `CSI 5 n` and `ESC Z` (`answersWho` turns a VT100 answer on)
- ndterm and ndtermx: the Config page no longer shows the two screen saver rows; only the RP2350pc board
  draws a screen saver
- ndterm: the F12 menu no longer leaves pieces of a higher box round a lower one (the main menu, then Send)
- C library, TDV 2200: `CSI n SP @` and `CSI n SP A` move the columns left and right (SL and SR,
  ND-1200 5.69 and 5.70), 40 columns when no number is given
- C library as the C# emulator: mode 1049 puts the cursor at home on the empty alternate screen, mode 47
  does not erase it, mode 1047 erases it when it is left; on a VT100 `CSI 3 J` leaves the screen
- TDV2200 key registry as the C# emulator: codes with Extended Control Mode off for STRYK, KOPI,
  FLYTT, FUNK, the three E-row keys and HOME; pad ENTER in Function mode; PC keys of the B row and
  the space bar; AVSN; the missing key names
- Keyboard mappers as the C# emulator: control codes, F13 to F20, application keypad, 7-bit codes
  of the national characters, simple codes in 2115 mode, ALT alone for the ALT keys, PUSH keys with
  ALT; Backspace on a VT100 sends BS
- Virtual keyboard as the C# emulator: key places and sizes, key texts, the lamps L1 EXP to L4 MSG,
  CTRL codes, 7-bit codes of the national characters; the texts of a key stay in their places when
  the language changes
- Screen as the C# emulator: scroll margins and origin mode for cursor moves, insert and delete line,
  wrap and reports; new-line mode acts on LF; DECSC and DECRC keep the rendition, character sets,
  origin mode and auto wrap; a VT100 answers CSI c, CSI > c and ESC Z and has double width and height
  lines; CSI sequences with an unknown intermediate byte are ignored
- CAN and SUB cancel the sequence that is being read
- TDV as the C# emulator: rectangles and the work area are line and column from 1 with the attributes
  last; NDRAR is CSI | and NDFC CSI }; NDLIWA and NDDLWA take no intermediate byte and only act
  inside the work area; mode requests answer with DEC's mode numbers
- TDV2200 font as the C# emulator: the capital O with dots is a capital; Swedish ^ and ~ and German @
  are the ASCII characters
- TDV2200 lamps as the firmware of the TDV 2200/9 S: CSI n S on, CSI n T blinking, CSI n R off,
  DCS L n s; S and T do not scroll
- VT100 font: the scan line characters o p r s are drawn on scan lines 1, 3, 7 and 9

## 0.1.0 (2026-02-27)

Initial release.

### Features

- VT100/ECMA-48 terminal emulation (cursor control, colors, attributes, scrolling, line drawing)
- TDV2215 terminal emulation with character sets, protected areas, work areas, LEDs
- TDV2200 terminal emulation with ISO 646 national variants, extended/transparent mode
- Canvas2D rendering with dirty-rect tracking and CSS scaling
- Bitmap font rendering for TDV2200 (8x16) and TDV2215 (9x14) ROM fonts
- System font rendering for VT100 mode
- Escape sequence state machine parser
- TDV keyboard mapping with all special keys and 12 national layouts
- Virtual keyboard component (SVG-based)
- Text selection (character, word, line, rectangular)
- Clipboard API integration
- Scrollback buffer search with match highlighting
- Web Audio API bell sound
- xterm.js-compatible API surface
- IIFE and ESM bundle outputs
