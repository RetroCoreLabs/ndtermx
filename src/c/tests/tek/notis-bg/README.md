# TDV 2200 graphics test streams (NOTIS-BG)

Reference data for testing the TDV 2200/9 S graphics option (the TD720 board, Tektronix 4010/4014
plus Tandberg's own `ESC "` commands). Each stream is what a real ND host sent to the terminal,
and each picture is what the real terminal firmware draws from it.

## The files, in this folder (`src/c/tests/tek/notis-bg`)

| Stream (host to terminal) | Picture | Bytes | Chart |
|---|---|---|---|
| `notis-bg-ex01-ex02.bin` | `notis-bg-ex01-ex02.png` | 19557 | Bar chart "Car sales overview", plain, hatched and filled bars |
| `notis-bg-ex03-ex04.bin` | `notis-bg-ex03-ex04.png` | 21311 | Pie chart "Animal farm", five fill patterns, one slice pulled out, italic text |
| `notis-bg-ex05-ex06.bin` | `notis-bg-ex05-ex06.png` | 14785 | Line chart "Smoothed curve": frame, axes, dotted grid. The data has no curve; the recording shows none either |

SHA-256 of the streams:
- `notis-bg-ex01-ex02.bin` 15397c3c92dbedb6d0de43e9e7e134f9e370db4461ae45c6c1cf03bd9b55ee9a
- `notis-bg-ex03-ex04.bin` e354afa7ab81c4ddd46f59aa5823242a3bac84ec546de855574f14f751217e6e
- `notis-bg-ex05-ex06.bin` 53695ba851359473ea228c10928f7a89fbaed3f379212d41f55d63b68eef3d23

## Where the streams come from

NOTIS-BG (ND-210793, version C04) on the ND machine D102, logged on as NOTIS, printing the example
documents EX01/02, EX03/04 and EX05/06 to the screen. Recorded on 2026-12-05 over a 7-bit line
at 9600 baud. Each `.bin` file holds only the bytes the host sent (the `<<<` lines of the log),
in order, from the start of BG up to the operator's first CR after the chart was drawn. The
terminal's replies (the `>>>` lines, including its answer to the identify request) are not in
the file; a test simply ignores what the emulator would send back.

Each stream starts with BG's text screen (ANSI-style text, set-up of the menu), then BG asks the
terminal to identify itself (`ESC " 17 h` wrapped in US), and then draws in graphics mode.

## Where the pictures come from

Rendered by RetroCore's TDV 2200/9 S emulator, which runs the terminal's real, unpatched firmware
on both processors: the 8085 main board (ROMs U93, U32) and the Z80 graphics board (ROMs U61,
U53, "TD720 FW067 V1.4"). So every dot is placed by Tandberg's own code, not by a decoder written
from the manual.

- Size: 720 x 350, one pixel per dot. The graphics picture is 720 x 336 dots.
- Text and graphics are overlaid in one picture, as on the real screen.
- Colours: black background, both text and graphics in the terminal's green.

## What to compare, and what not to

- Compare the graphics dots: position, line ends, fill patterns, hatching, text drawn as vectors.
- Line styles count: the firmware draws dotted and dashed lines when BG asks for them (the grid in
  EX05/06 is dotted).
- How text and graphics line up is an assumption: both pictures share their top-left corner.
  No photo of a real screen has confirmed this yet.
- The text screen at the end of each stream is BG's menu as left by the stream; it may differ from
  your terminal's text emulation in small ways (cursor, attributes) without the graphics being wrong.

## Making them again

RetroCore, test `Tdv2200GraphicsLinkTests.NotisBgExampleChart_Replayed_WritesStreamAndPicture`
(explicit). It writes the files to `RetroCore.Machines.TDV2200/screenshots/notis-bg/` in the
RetroCore repository. The source logs are in the NDInsight repository,
`Installation/Software/ND-210793/captures/2026-12-05/bg-ex0*-gifrun.hex.txt`.
