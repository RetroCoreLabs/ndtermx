# Tektronix 4010/4014 in the C library: design (draft, 5 December 2026)

What it is for: ndtermx draws Tektronix pictures in its window, and sintranx keeps the picture of
each SINTRAN terminal, without a window, for every viewer (a local window, an ssh user's ndterm,
MCP). Programs such as NOTIS-BG reach it with Tektronix bytes from their own GPGS library.

Sources (all in this repository unless said):

- What sintranx needs: `spec-tektronix-library-needs.md` and `analysis-graphics-tektronix-gks.md`
  in the sintranx repository, folder `src/docs`.
- The C# RetroTerm code, surveyed: `docs/c/research/tektronix/csharp.md`.
- Other Tektronix programs to check against: `docs/c/research/tektronix/oracles.md`.
- GPGS: `docs/c/research/tektronix/gpgs.md`.
- The Tektronix 4014 user manual: `docs/spec/Tektronix/4014-um.pdf` in the C# RetroTerm
  repository.

**State: planning only.** The C# RetroTerm is being changed a great deal right now (Ronny, 5
December 2026). `docs/c/research/tektronix/csharp.md` is a picture of the C# code before that work
and must be read again before any code is ported. No code is written until then.

**Changed 10 December 2026 (Ronny):** for the TDV 2200 the C library keeps the TD720 board's
own picture, 720 x 336 dots of one bit (30 KB), as the C# RetroTerm does since 7 December:
every line and point is written dot by dot through the board's draw, erase and invert writers,
lines are walked as board ROM 0811 walks them, and the window is painted from the picture
(`rt_td720_paint`). Invert, the cross-hair and hard copy need to know which dots are lit, which a
step list can only give by replaying it. The step list of section 3 is kept only as a later
option for a plain Tektronix 4014. Code: `src/c/shared/terminal/include/retroterm/rt_tek.h`, `src/c/shared/terminal/tek.c` (decoder),
`src/c/shared/terminal/td720.c` (board), `src/c/tests/test_tek.c` (the cases of the C# tests).

**The TDV 2200/9 S switching, from emu-tdv2200-9 (RetroCore running the real firmware), 10
December 2026** (its file `answers-from-emu-tdv2200-9.md` in the Tandberg folder kept outside this repository; READ = firmware,
RUN = measured):
- Only with set-up byte 0Bh = `G` (graphics board fitted; U93 21CB-21D1 into 5953, checked by
  U32 96D0 / 96E2); without it the bytes below are plain text.
- US (1Fh) starts graphics mode (control table U93 2473, entry 26FA; host bytes then go to U32
  97A9): each host byte goes to the board as 82h then the byte AND 7Fh (bit 7 dropped), not to
  the text screen. CAN (18h) ends it (U32 97BF). READ.
- ESC FF in graphics mode erases the board's picture and, through board code 84h (U61 02DB,
  main board U32 9754), the text screen too. READ and RUN.
- Board replies below 80h go straight to the host (U32 9700), e.g. its identify answer after
  ESC " 1 7 h (RUN). ESC c does not reset the 9 S (RUN).
- Both pictures show at once as far as the firmware tells; how they are mixed is not known
  (RetroCore OR-s them, an assumption). No "wait for a key" found in the firmware, and none in
  live NOTIS-BG runs: this differs from RetroTerm's note below and is open between the two.
- Measured later the same day (test Measure_TextSideOfGraphicsMode): the text cursor stays
  where it was before US; CR, LF, BEL and text between US and CAN never reach the text screen;
  text there is drawn by the board in its own font (US "ABC" CAN lights 53 dots; not built in C
  yet: the C# Td720TextFont table is the source to port). ESC [ ? 38 h and ESC ETX do nothing
  with Extended Control off (Extended Control on: not measured).
- Not known yet (asked as byte strings in `questions-for-emu-tdv2200-9-round2.md` in the Tandberg folder kept outside this repository):
  the cursor after CAN, BEL/CR/LF inside graphics, ESC [ ? 38 h, a key that ends graphics.

**RetroTerm's decisions of 10 December 2026, for the C code** (details and sources in the C#
RetroTerm's `docs/TEKTRONIX-NOTES.md`; open defects there in `docs/BUGS.md` B69, B70, B72-B74):
- One Tektronix 4014 screen model, built as the real storage tube: vectors and alpha text (four
  sizes, ESC 8 to ESC ;) stay on the one picture until PAGE (ESC FF) erases both. Line styles
  ESC ` a b c d (EK-VT3XX-GP-002 p.215; in Tektronix mode ESC c is a line style, not a reset).
  GS BEL xy draws (070-5141-01 p.7-13), but not on the TDV 2200 board. ESC ENQ answers the
  status byte and the position. The status byte was 68h until 22 December 2026; since then it is
  the 4014 manual's (35h alpha, 37h margin 2, 39h graph mode; Ronny's decision, see below). GIN: ESC SUB raises the cross-hair, one pick, the key then the position.
- Position reports are X first: HiX LoX HiY LoY, each (value >> 5) + 20h and (value & 1Fh) +
  20h (070-5141-01 p.7-335; vttest and the TD720 light-pen report agree). The ND graphic
  terminal's seven-byte answer is still Y first in RetroTerm and not verified: not copied.
- Each terminal decides how the screen is shown: a 4014 shows it whole; a VT340 has one bitmap
  (CSI 2 J erases both); xterm a separate window (CSI ? 38 h in, ESC ETX back; gnuplot
  `set terminal xterm` sends exactly that); the TDV 2200 switches to graphics, draws, and waits
  for a key before going back to text - to be confirmed in the board ROM, with the key, before
  anyone builds it. The C code waits for that result.
- TDV 2200 light pen (board ROM 067141): ESC " 1 q selects it, ESC SUB waits for one hit, the
  report is @ X Y CR (X first, as above); with no pen the keyboard cross-hair; no continuous
  tracking (the host sends ESC SUB again).
- ESC " without US first is dropped by the TDV and the rest shown as text (U93 2718).
- The board's scaling, dot_x = (tek_x * 719 + 511) / 1023 and dot_y = (tek_y * 335 + 389) / 779,
  is `rt_td720_dot_x` and `rt_td720_dot_y` (the same rounding); on the RP2350pc no 1024 x 780
  buffer is needed.
Test programs on ubuntu18lts (ssh ronny@ubuntu18lts from WSL): gnuplot 6.0 (`~/gnu.sh` runs
`~/tek.gp` with `set terminal xterm`; `set term tek40xx` gives the plain stream, the same as the
C# test file sin.tek40xx) and vttest 2.7 in `~/rt-vttest/vttest-20251205`, menu 11, 8, 6 (5-byte
12-bit addresses, GS BEL lines, fonts, GIN: a plain 4014 / xterm test, not the TDV board).

**NOTIS-DRAW and its mouse (13 December 2026).**
- The TDV 2200's two ROM sets have no mouse code (emu-tdv2200-9, read). ND sold two graphics
  boards for the terminal: the Graphic Option ND 103211 and the Tracer Graphics Option ND 110072;
  only the Tracer takes the Mouse Option ND 110073 (NDInsight ND-103200-A1-EN, "Available
  Options"). That the ROMs at hand are those of the first is inferred: no Tracer ROM is known.
- NOTIS-DRAW B04 (`DRAW0-B04:PROG`, tables at 2D87Ah and 3105Ch) asks the board's name with
  ESC " 17 h and sends ESC SUB, ESC " 13 ; 255 l (reports end in CR), ESC " 5 ; 1 h, and
  ESC " 31, 35, 42, 20 to 23 and 9, which the TD720 code read so far does not have (meaning
  unknown; the Tracer's, GUESS). It never holds ESC " 1 q: it does not use the light pen. Its help
  text knows a left mouse key (a point) and a right one (the nearest grid point).
- Without a mouse: arrow keys move the cross, SPACE clicks (handbook ND-63.045.1 page 17). That is
  the TD720's keyboard cross-hair, now in `src/c/shared/terminal/td720.c` (ROM 1BF7-1EB0, after the C#). In ndtermx
  the PC mouse moves that cross and the left button picks with SPACE. Not on the real terminal.
- Not built: the blinking cross (ESC " 12 ; 1 h), the right button, ESC " 31, 35, 42 and the rest.
- Tried on 13 December 2026: NOTIS-DRAW B04 on a copy of the D102 pack in nd100x, terminal type 93,
  ndtermx over telnet. Box, ring, frame, wedge and text placed by mouse clicks, an object marked
  by a double click (150 ms apart), E back to the menu: all work. Not tried: hatching, curves,
  mesh, storing, printing, a slow serial line.
- Told "TD720" it sends only ESC " 0 d, 1, 2, 5, 9, 12, 13, 15, 17, 21, 22, 23 and ESC / a b d. The
  31, 35 and 42 of its tables never came, so they are for another board. ESC " 9 h (erase the
  picture, not the text) was missing in the library and is built now. The others set defaults, or
  have a number of 19 and up, which the board ignores (0421).
- The bytes of ND's own mouse: not known. The TDV 1200's ROM has mouse code ("Mouse Channel",
  "Mouse Resolution", "Mouse not connected!"), not read yet.

## 1. Facts that shape the design

- The C# code covers only part of the 4014. It decodes 10-bit addresses; the 4014 Extra byte is
  read but its two bits are lost; special point plot (ESC FS), intensity, the beam modes (ESC h to
  ESC w), a GIN report from a key or the mouse, and the CR/EOT end of a report are not built
  (csharp.md sections 1, 3, 5). So the port from C# gives the 4010 core; the rest is written from
  the 4014 manual, with the other programs as the check.
- The C# code draws pixels while it decodes and composites every plane after every byte
  (csharp.md section 2). That part is not ported: the C library keeps a list of steps.
- xterm and Tek4010 disagree on the ESC ENQ status byte (0x34 against 0x20) and on the end of a
  reply (oracles.md). Decided 22 December 2026 (Ronny): the 4014 manual's "Status Byte
  Definition" (bits numbered 1 to 8): 35h in alpha, 37h at margin 2, 39h in graph mode. The TD720
  ROM routine 07BA sends 35h in text mode as well (C# RetroTerm docs/spec/TDV2200/
  TDV2200-GRAPHIC-OPTION-TD720.md). The old 68h came from an example in the C# repository's
  docs/spec/Tektronix/nd-graphic-terminal-analysis.md with its bits counted from 0; the ND test
  program graphic-term-b00 it analyses only stores the byte.
- GPGS draws text, dashes, markers and circles from short lines by default (gpgs.md section 2):
  the list must take many short vectors cheaply.
- NOTIS-BG refuses to draw without the TD720 identify answer (analysis, section 2). The answer is
  known from the ROM; it comes early so that NOTIS-BG can be captured as test input.

- The TD720 does more than plain Tektronix. The GPGS manual's page on its driver 63 (the TDV 2200
  graphic option) gives 720 x 336 dots in one colour, solid fill with 10 built-in and 9
  program-defined 8 x 8 patterns, drawing and reading back blocks of dots, erasing parts of the
  picture, 5 line styles and circle arcs drawn by the board, text in 9 sizes and 4 directions, and a
  graphic cursor that reports with a typed character (sintranx session, checked against the saved
  manual; sintranx `src/docs/analysis-gpgs-f.md`). The manual gives no byte codes. These must be
  the board's own command groups `ESC "`, `ESC /`, `ESC '` and `ESC *`; their codes come from the
  ROM (session retroterm-ibm). The step list leaves room for fill, arcs and partial erase; they are
  built when the codes are read.
- What the other programs do with a long picture (read 5 December 2026): xterm keeps the raw bytes
  in 1024-byte blocks, adds blocks without a limit, stops the program when memory runs out, frees
  them only at ESC FF, and redraws by decoding the bytes again (`Tekproc.c` lines 839-851, 843,
  1011-1030, 982-998). Tek4010 keeps only a pixel picture, so it never fills and cannot redraw at
  another size (`tube.c` lines 737, 1053). tek2plot keeps nothing (not checked in its source).

## 2. Three layers

```
bytes --> [1 decoder, plain C] --> step list --> [2 drawing interface] --> [3a SDL]     ndtermx, sintranx
                 |                     |                                --> [3b pixels]  tests, --shot, MCP
                 +--> replies          +--> [encode] --> bytes again (a viewer that joins later)
```

1. **Decoder** (`rt_tek`), in the terminal library: plain C11, no SDL, no threads, no files, no
   allocation per byte. The caller gives the step buffer and the reply buffer.
2. **Drawing interface** (`RtTekDraw`): the caller's functions for a line (with style and beam), a
   point, a text run, clear, frame start and end. `rt_tek_draw` walks the steps from a given one and
   calls them, scaled from Tektronix coordinates to the target with the 1024 x 780 shape kept.
3. **Two ways to draw, each written once:**
   - a. SDL, in its own small library `rttek_sdl` beside the main one, so the main library never
     needs SDL: lines and points through `SDL_Renderer` on the graphics card, at any window size.
     Used by ndtermx and sintranx.
   - b. Pixels, in the main library, into the existing `RtSurface`: the same bytes always give the
     same pixels. Used by the picture tests, ndtermx `--shot` and MCP pictures.

## 3. The store and the step list

The store (serial numbers, change counter, copy from serial N, growth with a cap) is written once
and also holds the native records of decision 4; what follows is the Tektronix kind.

- One step: kind (vector, point, text, erase marker), x0 y0 x1 y1 in 4014 units (0 to 4095 across,
  the 10-bit addresses of a 4010 multiplied by 4, so one space serves both), line style, beam mode
  (normal, write-through, defocused), intensity of a special point, character size; a text step
  points into a text area of the same buffer.
- The caller gives the buffer and its size. Steps carry a serial number that only rises; a change
  counter rises on every change.
- `rt_tek_steps(tek, first, out, cap)` copies from serial `first`, so a viewer draws only what is
  new since its last frame.
- Storage-tube rule: the list grows until ESC FF, which empties it and leaves one erase marker.
- Write-through: shown once, then dropped, as on the tube. The step is given to viewers through the
  same copy call with a "do not keep" flag, and is not stored.
- Full list (Ronny, 5 December 2026): the list grows, as xterm's does, through a function the
  program gives to get more room, and only ESC FF frees it. A cap set by the program stops runaway
  growth: at the cap the oldest steps go and a flag says so. Nothing is dropped below the cap. A
  program that gives no growing function has a fixed buffer, with the same rule at its end. Tests
  use a tiny cap.

## 4. Where it plugs in

- In `RtTerm`: the TDV 2200 gets a Tektronix part that reads bytes only in the ground state, as the
  C# does (csharp.md section 1): GS, FS, RS, US, CAN, CR change mode as the TD720 does. sintranx and
  ndtermx do not look at the bytes themselves.
- A model of its own, `RT_MODEL_TEK4014`, for a pure 4014 (74 x 35 text up to 133 x 64).
- Text in alpha mode stays on the cell grid. How text and drawing stack on the TD720 is not
  measured and is written down as such.

## 5. Replies

Into the existing reply path (bytes the caller sends back as typed input):

- ESC ENQ status: 4014 manual page 3-30; TD720 routine 07BA not read, until then the C# 7-byte form
  marked "not measured".
- GIN (ESC SUB): the library reports "crosshair up"; the caller gives the position in Tektronix
  units and the key; the library writes the reply and its end (CR, CR EOT or none, set by the
  caller until the TD720 straps are known).
- TD720 identify `ESC " 17 h`: the ROM text and the two end characters set by `ESC " a;b l`
  (ROM routine 04F3).

Every reply carries its source in a comment; anything not measured says so.

## 6. Encode (dropped)

Dropped by Ronny on 22 December 2026: the 4014 code keeps a dot picture, not a list of steps, so
there is nothing to encode from, and no program needs the bytes back.

**For later, 4096 x 4096 points:** the 4014's Extra byte gives two more bits of X and Y. They are
read and dropped today, as the picture is 1024 x 1024 and no screen here shows more dots. Worth
building only with a screen of higher resolution (Ronny, 22 December 2026).

## 7. Decisions for Ronny (asked one at a time)

1. Decided: grow with a cap (section 3).
2. The status reply on the TDV until ROM routine 07BA is read: waits until the C# work is done
   (Ronny, 5 December 2026).
3. Decided (Ronny, 5 December 2026): the native drawing interface for new programs lives in this
   library. Whole batches of lines, markers, text and fills in one call, checked before anything
   is stored. Old ND programs keep their own GPGS and reach the library through Tektronix bytes.
4. Decided (Ronny, 5 December 2026, after sintranx `src/docs/analysis-graphics-architecture.md`):
   one store, two record kinds. One store type (serial numbers, change counter, copy from serial N,
   grow with a cap) and one set of drawers (SDL, pixels) hold either Tektronix steps or native
   records. A terminal's store holds only Tektronix steps, so encoding back to bytes stays exact; a
   window's store holds native records; the two are never turned into each other. sintranx maps its
   window call 175B records onto the native kind.

## 8. Tests

Each rule gets a test that names its source (manual page, C# file and line, ROM routine).

1. Unit tests from the 4014 manual, one per rule: address bytes and omitted bytes, the Extra byte,
   the four modes, incremental plot, special point plot, line styles, beam modes, character sizes,
   margins, erase, CAN, bypass.
2. C# against C: a `tek4014` model in the C# `CParityCases` tool writes the points of the C#
   decoder for the cases in `src/c/tests`; C must give the same, for what the C# builds. Differences go
   in a known-differences file with the manual page that decides them.
3. tek2plot (GNU plotutils) runs without a window: its output for the same byte files is turned
   into steps by a small test tool and compared. It is found through the environment variable
   `RT_ORACLES`; without it the test says so and is skipped, never passed silently.
4. xterm `Tekproc.c` is read as a second spec where the manual is unclear.
5. Round trip: encode then decode gives the same steps, for every corpus file.
6. Pictures: the pixel drawer over the corpus gives stored pictures, compared exactly.
7. Full list and write-through each have a test.
8. Random bytes never crash or read outside a buffer (run under the sanitizer build).
9. Input files: the 3 gnuplot files of the C#, the 10 tek2plot samples, files written by gnuplot,
   and NOTIS-BG captured on real SINTRAN in nd100x. The Tek4010 plot files are for personal use
   only: used through `RT_ORACLES`, never committed.
10. SDL: a test that the SDL drawer makes the right calls with the right numbers (graphics cards
    draw lines differently, so no pixel compare there).
