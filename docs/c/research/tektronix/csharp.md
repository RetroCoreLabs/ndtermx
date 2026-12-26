# The Tektronix 4010/4014 code of the C# RetroTerm, surveyed for the C port (5 December 2026)

**Read again on 6 December 2026**, after the C# rework (C# commit 8db8c78). Section 0 below is
that reading; sections 1 to 6 are the reading of 5 December and are kept where section 0 does
not say otherwise.

## 0. The code as it is on 6 December 2026

Files (under `src/RetroTerm.Core/Terminal/` of `RETROTERM_CS`): `Graphics/TektronixVectorDecoder.cs`
(318 lines), `Graphics/TektronixPlotter.cs` (189), `Graphics/TektronixGinEncoder.cs` (192),
`Graphics/GinRouter.cs` (140), `Graphics/LinePattern.cs` (86),
`Graphics/NorskDataGraphicsModule.cs` (457, the TDV 2200 graphic option),
`Emulators/Tektronix/Tek4014Emulator.cs` (706).

Decoder (`TektronixVectorDecoder.Consume`):
- GS graph, FS point plot, RS incremental, US alpha; CAN in a graph mode goes to alpha. Each of
  them starts a new figure (the next point is a move).
- Address bytes: 0x20-0x3F is high Y, or high X once a low Y was seen; 0x60-0x7F is low Y;
  0x40-0x5F is low X and ends the point. 10 bits per axis.
- **Still no 4014 Extra byte**: a second 0x60-0x7F byte only overwrites low Y (inferred from the
  code: `_lowY = b & 0x1F` with no count of how many came). So 12-bit addresses still lose their
  two low bits, and a stream with an Extra byte gives the wrong low Y.
- Incremental plot: space is beam off, P beam on, D E A I H J B F are the 8 directions
  (N NE E SE S SW W NW), one unit each; any other byte is counted and skipped.

Plotter (`TektronixPlotter.OnVectorPoint`): still draws pixels at once, no list. Point plot sets
single dots. A move restarts the line pattern. 5 patterns as 16-bit masks
(`LinePatternMask.For`): solid FFFF, dotted AAAA, dot-dash F080, short dash CCCC, long dash F0F0.
TDV board dots: with `CoordinatesAreDots` set (TDV `ESC "5;1h`), a point is turned into Tektronix
units as `x = (x * 1023 + 359) / 719`, `y = (y * 779 + 167) / 335` (board 720 x 336).

Emulator (`Tek4014Emulator`), 74 x 35 text:
- ESC ENQ: a 5-byte report, status byte 0x68 and the **crosshair** position
  (`SendIdentificationReply`, `GinRouter.TryBuildReport`). The 4014 manual has the beam position
  there; this is a difference to check against manual page 3-30.
- ESC FF: erase, alpha, home, margin 1, bypass off, pattern solid, writing mode overlay.
- ESC SUB: crosshair up, GIN armed; the report is 5 bytes, coordinates clamped to 0-1023, one
  report per arming. No CR / EOT end bytes.
- ESC ETB: hard copy as sixel to the print sink; ESC CAN: bypass on (characters dropped).
- ESC 8 9 : ; character sizes 1 to 4, ESC 0 is size 4, ESC 1 2 3 size 1.
- ESC ` a b c d select the 5 patterns; e f g are solid.
- ESC / 0 d, ESC / 1 d, ESC / 2 d: writing mode overlay, erase, complement (DEC's, not 4014).
- Leaving a graph mode puts the text cursor at the cell of the last point.
- A line feed on the last row switches between margin 1 and margin 2 (column 0 or the middle).
- Not there: special point plot (ESC FS), intensity, the 4014 beam modes (ESC h to ESC w),
  write-through, the GIN key reply.

TDV 2200 graphic option (`NorskDataGraphicsModule.HandleSequence`, `ESC " n ... h/l`):
5 board dots on/off; 6 crosshair and GIN (ND report 7 bytes: the 5 above and two model bytes
masked to 7 bits); 8 fill a rectangle (coordinates read as Tektronix units, marked as an
assumption in the code); 9 clear the picture; 10 crosshair shown or hidden; 17 identify
(answered by the TDV 2200 emulator); 24 a circle, drawn at once (assumption in the code);
30 counted. `ESC /` sequences are counted, not drawn. The picture is always shown, text and
picture overlaid.

TestServer (`src/tests/RetroTerm.TestServer/App/GraphicsTestSuite.cs`,
`NorskDataGraphicsSuite.cs`): main menu 5 is the graphics menu. Tektronix: 5 box, grid,
diagonals; 6 axes with labels at their ticks; 7 text and vectors together. TDV 2200: 9 the board
questions (with the replies the server expects); N, P, L the three captured NOTIS-BG charts;
D a drawing demo of 5 pages (line styles, filled boxes, board dots, a curve). The streams were
captured on 6 December 2026 with `src/c/tools/capture_testserver.py` into `src/c/tests/tek/testserver/`.
Test 9 says what the server expects back, for example after a move to (512, 390), ESC ENQ must
answer `35 30 20 2C 27 0D` (x 512, y 391 after the board's rounding).

Read from the C# RetroTerm repository (set `RETROTERM_CS` to its root; on Ronny's machine it is
the RetroTerm checkout). Every fact has its file and line. "Inferred" marks a reading of the code,
not a quote.

Short names:

| Name | File, under `src/RetroTerm.Core/Terminal/` unless said |
|---|---|
| EMU | `Emulators/Tektronix/Tek4014Emulator.cs` |
| DEC | `Graphics/TektronixVectorDecoder.cs` |
| PLT | `Graphics/TektronixPlotter.cs` |
| GIN | `Graphics/TektronixGinEncoder.cs` |
| RTR | `Graphics/GinRouter.cs` |
| PAT | `Graphics/LinePattern.cs` |
| WM | `Graphics/GraphicsWritingMode.cs` |
| SRF | `Graphics/InMemoryGraphicsSurface.cs` |
| ISF | `Graphics/IGraphicsSurface.cs` |
| VP | `Graphics/GraphicsViewport.cs` |
| CMP | `Graphics/GraphicsCompositor.cs` |
| NDM | `Graphics/NorskDataGraphicsModule.cs` |
| TDV | `Emulators/TDV/TDV2200Emulator.cs` |
| BASE | `Emulators/TerminalEmulatorBase.cs` |
| GAP | `docs/TEKTRONIX-4014-GAP-2026-08-17.md` (repository root) |
| NDSPEC | `docs/spec/Tektronix/nd-graphic-terminal-analysis.md` (repository root) |
| T | `src/tests/RetroTerm.Tests` (repository root) |

## Short summary

- The decoder is a small state machine with 10-bit coordinates only. The 4014 Extra byte is not
  decoded: it lands in Lo Y and the real Lo Y overwrites it (a test pins this). Special point plot
  (ESC FS), intensity and the beam modes are not built. CR, LF and BEL in graph mode do not leave
  graph mode.
- Output is pixels, drawn while decoding: Bresenham straight into a 1024 x 780 ARGB surface, all
  planes composited again after every coordinate byte. No vector list is kept.
- GIN: the only report built is the ESC ENQ reply, 5 bytes on the 4014 and 7 on the TDV, both led
  by status byte 0x68. ESC SUB arms GIN, but a key or mouse pick sends nothing, and no CR or EOT is
  ever sent.
- Tests: 118 methods in 12 files; 3 gnuplot corpus files, 4010 subset only; no test compares
  pixels with a stored picture.
- CParityCases has no Tektronix model; it can get one at `src/tools/CParityCases/Program.cs:84`.

## 1. State machine

**Who sees a byte first.** When `HasGraphicsInput` is true the chunk goes through
`ProcessDataWithGraphics` one byte at a time (BASE:1212-1214, BASE:917). `TryConsumeAsGraphics`
gives the byte to the graphics side only when `Parser.State == Ground` (BASE:904-905); inside an
escape sequence every byte goes to the ANSI parser. For the 4014 `HasGraphicsInput` is always true
(EMU:156). The byte goes to `PLT.ConsumeVectorByte`, then `DEC.Consume` (EMU:168-193); when the
decoder returns false, to the parser. The TDV 2200 uses the same gate
(`Emulators/TDV/Components/TDVInputProcessor.cs:111`).

**Modes** Alpha, Graph, PointPlot, Incremental (DEC:15-36); starts in Alpha (DEC:91). In every
mode GS goes to Graph (DEC:144), FS to PointPlot (DEC:149), RS to Incremental (DEC:154), US to
Alpha (DEC:159); each calls `BeginFigure`: the next point is a move and a half-read coordinate is
dropped (DEC:300-304). In Alpha every other byte is text (DEC:165). In a drawing mode CAN goes to
Alpha (DEC:172-177); any other C0 (ESC, CR, LF, BEL, BS) returns false and goes to the text side
with graph mode kept (DEC:178), so CR in graph mode does not return to alpha (inferred).

**Address bytes** (DEC:186-222). 0x20-0x3F: Hi Y if Lo Y has not been seen for this point, else
Hi X (DEC:186-199). 0x60-0x7F: Lo Y, sets "Lo Y seen" (DEC:201-206). 0x40-0x5F: Lo X, ends the
point: X = hiX<<5|loX, Y = hiY<<5|loY, `PointReady(X,Y)` raised (DEC:208-220). Omitted bytes keep
their last value (DEC:118-119). The Hi Y / Hi X rule is marked "NOT IN THE ND SPEC ... derived, not
quoted, and has not been confirmed against hardware" (DEC:56-60). The 4014 Extra byte is not
decoded; the test `T/Terminal/Graphics/TektronixVectorDecoderTests.cs:286-321` pins that and
cites 4014 manual Table F-2. No 4096 addressing.

**Incremental plot** (DEC:249-292; 4014 manual Table F-5, Appendix F, DEC:231-232). SP = beam off,
P = beam on, sticky. D=N, E=NE, A=E, I=SE, H=S, J=SW, B=W, F=NW; each step +-1 unit, +Y north
(DEC:267-274). Each step sets `NextPointStartsAFigure = !beamOn` and raises `PointReady`
(DEC:283-290). Other bytes are counted in `IncrementalBytesIgnored` (DEC:276-280). The position is
not clamped (inferred). The beam is not reset by RS, only by `Reset()` (DEC:309-317).

**Point plot.** Each point is one `SetPixel` (PLT:135-147). Special point plot (ESC FS) and the
intensity byte are not built: no case in EMU:210-261.

**Beam, focus, z-axis (ESC h..w):** not built; no case in EMU:351-410.

**Escapes on the 4014.** C0 after ESC is told from a bare C0 by `Parser.State == Escape`
(EMU:208): ESC ENQ status reply (EMU:212); ESC FF `EraseScreen` (EMU:220); ESC SUB crosshair
visible and `Gin.Arm` (EMU:228, EMU:618-623); ESC ETB sixel hard copy and bypass off
(EMU:236-252); ESC CAN bypass on (EMU:254). Character sizes ESC 8 9 : ; give sizes 1-4
(EMU:358-361); ESC 0 size 4, ESC 1 2 3 size 1 (EMU:368-371). Line patterns ESC ` a b c d give
Solid, Dotted, DotDash, ShortDash, LongDash; ESC e f g Solid (EMU:375-382). Writing modes
ESC / 0 1 2 give Overlay, Erase, Complement, and one following `d` is swallowed (EMU:399-407,
EMU:460-464, EMU:566); a DEC VT300 addition, not 4014 (WM:15-19).

**Alpha mode.** Grids: size 1 74x35 (default, EMU:72,77), 81x38, 121x58, 133x64 (EMU:329-348); a
size change resizes the whole text buffer (EMU:319-324); source DEC VT330/340 "4010/4014 Mode"
(GAP:5-6, GAP:72-79). Text goes to ordinary text cells, not the graphics plane (inferred, EMU:482,
EMU:111-113). Two margins (EMU:540-556): margin 2 starts at column Width/2; filling the last cell
switches margin and returns to row 0 (EMU:480-491); LF on the last row switches margin
(EMU:502-508). Leaving graph mode puts the text cursor at the cell of the last point
(EMU:178-181, EMU:670-688), marked "DERIVED, not quoted" on the TDV (TDV:227-228).

**Erase (ESC FF)** (EMU:586-613): clears both planes and the text, homes, resets the plotter
(Alpha, solid, phase 0), bypass off, margin 1, Overlay. It does not lower the crosshair or disarm
GIN (inferred). US does not erase, although the quoted manual sentence says selecting alpha mode
erases the screen.

**Line styles** (PAT:21-25): 16-bit masks, LSB first, one bit per pixel: Dotted 1010101010101010,
DotDash 1111000010000000, ShortDash 1100110011001100, LongDash 1111000011110000, Solid 0xFFFF.
Marked CHOSEN, not documented. The phase carries through corners and resets on a move.

**TDV 2200.** Graphics set up at construction (TDV:88, TDV:103-127); the decoder always listens in
Ground (inferred). The drawing plane is hidden until `ESC " 17 h` (NDM:104-107, NDM:305-308);
`ESC " 17 l` hides it. `ESC " 17 h` also sends the identify text "TD720 FW067 V1.4 (C) Copyright
Digital Engineering, Inc. 1984" and CR (TDV:180-181, TDV:279-283; source the TD720 ROM, TDV:272-276).
ESC ENQ sends 7 bytes (TDV:377-388, TDV:405-421). ESC FF and ESC SUB have no handler on the TDV
(TDV:369-391); GIN is armed by `ESC " 6 h` / `6 l` (NDM:242-247, NDM:320-324). Line types work only
while plotting; outside graph mode ESC c is the TDV reset (TDV:524-541). No character-size
escapes (TDV:492-496).

## 2. Output

The decoder raises `PointReady(x,y)` with flags `NextPointStartsAFigure` and `Mode`; no list is
stored. PLT:125-157 turns each point into pixels at once: `VP.ToSurface` (VP:151-158, double with
`Math.Round`); PointPlot `SetPixel`; a move draws nothing and resets the phase; a draw calls
`DrawLine(..., pattern, ref phase)`. For the 4014 the logical and surface sizes are both
1024 x 780 (EMU:114-118): X = x, Y = 779 - y; Y 780-1023 is clipped (inferred). `SetPixel`
(SRF:586-641) writes 32-bit ARGB and honours the writing mode. `DrawLine` (SRF:758-833) is
Bresenham; it swaps the endpoints into a fixed order (SRF:771-775) and returns phase = step & 15.
Two planes, "tek-drawing" and "tek-gin" (EMU:120-126); CMP:179-198 blends all visible planes and
swaps buffers after every byte in a drawing mode (EMU:186-190). The crosshair is two full-length
lines (EMU:643-644). One colour, the foreground, default (0,255,136) (EMU:159-165).

## 3. GIN, status, identify

- Report bytes: lead byte, 0x20|hiY, 0x60|loY, 0x20|hiX, 0x40|loX, clamped to 0-1023 (GIN,
  `Encode`). Source: NDSPEC worked example `68 2C 66 30 40 40 40` (NDSPEC:168), pinned by
  `GinRoutingTests.TheWorkedExampleFromTheSpecEncodesByteForByte` (GIN:19-22).
- ND 7-byte form: the 5 bytes plus two model bytes, each & 0x7F; NDSPEC contradicts itself (its GIN
  section says bytes 5 and 6 are "CR/EOT optional", NDSPEC:363-364). Marked "NOT been confirmed
  against hardware" (GIN:105-115). TDV model bytes 0x40 0x40, meaning unknown (TDV:114-124).
- No CR or EOT is ever sent; NDSPEC says a key report ends with CR "if strap option selected"
  (NDSPEC:347-353).
- Router: `VP.ToLogical` rounds and clamps to 0-1023 x 0-779 (VP:167-179); one arming gives one
  report (RTR, `TryBuildReport`).
- ESC ENQ on the 4014 arms GIN then sends 5 bytes led by 0x68 (EMU:87, EMU:657-665); NDSPEC cites
  4014 manual page 3-30 for the status bits (NDSPEC:130-143). The status byte is a constant
  (inferred).
- A pick from the user is not wired: the only callers of `TryBuildReport` are EMU:662 and TDV:417,
  both ESC ENQ.

## 4. Tests

118 methods in 12 files:

| File (under T) | Methods | What |
|---|---|---|
| `Terminal/Tek4014EmulatorTests.cs` | 11 | setup, plane, ESC FF, FF, ENQ 5 bytes, SUB arms GIN, DA silent, cursor at last point, reset, geometry, text |
| `Terminal/DecTekModeTests.cs` | 9 | the DEC mode |
| `Conformance/TektronixCorpusTests.cs` | 6 | corpus on the TDV: draws, first vector kept, cursor, labels as text |
| `Avalonia/TektronixVectorRenderingTests.cs` | 5 | rendering |
| `Avalonia/TektronixCorpusRenderingTests.cs` | 4 | only `HasAnythingToDraw()`, saves PNGs |
| `Avalonia/Tdv2200TektronixRenderingTests.cs` | 9 | line types, ESC c clash |
| `Avalonia/ManualPlan/M5TektronixTests.cs` | 5 | sheets judged by eye, ink counts |
| `Terminal/Graphics/TektronixVectorDecoderTests.cs` | 23 | modes, 1024x1024 round trip, omitted bytes, Hi Y/Hi X, Extra byte, incremental, beam, reset |
| `Terminal/Graphics/GinRoutingTests.cs` | 16 | GIN encoding and routing |
| `Terminal/Graphics/TektronixBypassTests.cs` | 7 | bypass |
| `Terminal/Graphics/TektronixCharacterSizeTests.cs` | 9 | sizes and patterns |
| `Terminal/Graphics/TektronixMarginsAndWritingModeTests.cs` | 14 | margins, writing modes |

Corpus `T/Conformance/tektronix/`: `box.tek40xx` 2192 bytes, `points.tek40xx` 3191, `sin.tek40xx`
979, all from gnuplot's `tek40xx` driver, 4010 subset (the Extra byte is never used).

Spec files in `docs/spec/Tektronix/`: `4014-um.pdf` (9.7 MB), `070-5141-01.pdf` (42 MB, not read),
`nd-graphic-terminal-analysis.md`, `retroterm-nd-graphics-plan.md`. Also
`docs/manual-tests/M5-TEKTRONIX.md` (not read).

CParityCases (`src/tools/CParityCases/Program.cs`, 197 lines): reads `case NAME MODEL HEX`,
writes cursor, sent bytes, bell count, title and rows; models tdv2200 and vt100 only
(Program.cs:84-86). A `tek4014` model fits at Program.cs:84, writing a vector log from
`Plotter.Vectors.PointReady` and/or a hash of the output pixels (CMP:53, SRF:492).

## 5. Gaps and "not confirmed"

Marked in the code: DEC:56-60 (Hi Y / Hi X rule), GIN:105-115 (7-byte reply), TDV:114-121 (model
bytes), PAT:21-25 (masks chosen), EMU:437-447 (bypass), TDV:227-228 (cursor at last point),
TDV:534-537 (ESC c), NDM:252-256 and NDM:281-290 (ND rectangle and circle), TDV:274-276
(ESC " 17 h). Stale class comment: EMU:34-35 and EMU:46-51 say sizes, patterns, writing modes and
margins are missing; all are built.

Missing (inferred from absent code): the Extra byte and 4096 addressing; ESC FS and intensity;
beam and focus modes; the Tektronix meaning of C0 in graph mode; key or mouse GIN reports and the
CR/EOT end; a real status byte; vector clipping (only per pixel); clamping of incremental plot;
ESC FF and ESC SUB on the TDV; ESC FF does not disarm GIN; no separate 4010 profile.

## 6. What fits badly in a C library

1. Events (`PointReady`, `FirstVectorDrawn`) become return codes or one callback with a context.
2. Pixels drawn while decoding, with 3.2 MB planes, two of them plus two composite buffers: a C
   library emits steps into a caller buffer and draws only on request.
3. Compositing after every byte walks 798,720 pixels per byte.
4. Floating point in VP: .NET `Math.Round` rounds half to even, C `round()` half away from zero;
   one-pixel differences where the scale is not 1.0 (DEC mode). The 4014 mapping is exact.
5. The Bresenham endpoint swap (SRF:771-775) also moves where the dash phase starts; copy it
   exactly for pixel parity.
6. A character-size change reallocates the text buffer (EMU:346); in C size it for 133x64 once.
7. 4014 logic spread over EMU, DEC, PLT, RTR, GIN, VP and BASE; ESC FF against FF depends on the
   shared parser running a C0 inside an escape without dropping the sequence (EMU:198-208).
8. The swallowed `d` of the writing-mode escape is state that crosses layers (EMU:386-399,
   EMU:460-464).
9. Exceptions for short buffers (GIN); C returns an error code.
10. Alpha text arrives as a code point; whether the parser decodes UTF-8 in a Tek stream is
    unknown. The C port keeps it 7-bit.
11. `SendResponse` and `PrintGraphics` become a caller reply buffer; the sixel hard copy is a
    separate feature.
12. The decoder is integer-only and deterministic; only the theme colour and the double buffer are
    environment-dependent, and C needs neither.
