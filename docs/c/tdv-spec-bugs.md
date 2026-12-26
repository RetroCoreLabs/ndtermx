# TDV 2200/9 S spec: cases the C library fails

Every case of `src/shared/spec/tdv2200/` (version 1.0.0) is run by `src/c/tests/test_tdv_spec.c`. A failing case
fails the test by its id, with no tolerance count (Ronny, 8 December 2026). The one exception is
a short list of cases where the library differs from the measured terminal on purpose, each with
Ronny's decision (12 December 2026). Such a case is not counted as failed, but it must keep
failing: if it starts to pass, the test fails and says so, so the change is seen.

State on 12 December 2026:

    ./src/c/build/tests/test_tdv_spec

```
keys.json             1142 run,  1142 passed,     0 failed
host-sequences.json    653 run,   653 passed,     0 failed
pc-keymap.json         117 run,   117 passed,     0 failed
differs on purpose: B-esc-23-36 (still differs)
```

## Open: not settled by any source

| case | what is missing |
|---|---|
| CTRL with the pad's own space key D54 in Numeric Pad Function Mode | The C library and TypeScript still send its function code with CTRL, the same as without. The 24 December 2026 measurement (below) did not press it: D54 has no PC key in the RetroCore rig. Needs: D54 pressed by its keyboard-line code on the 9 S firmware, with and without CTRL. |

## Differs on purpose

| id | why |
|---|---|
| `B-esc-23-36` | ESC # 6. The TDV stores a double-width row as character, space, character, space over all 80 cells, with attribute 0Eh and the cursor column doubled (U93 279A-2845). The library keeps 40 cells and a double-width row flag. On the screen the two look the same, so changing the storage and every screen drawer gains nothing (Ronny, 12 December 2026). |

## Fixed on 24 December 2026, measured on the 9 S firmware

CTRL with a key of the numeric pad (0 to 9, the decimal point, minus and ENTER: A51, B51 to B53, C51 to C54, D51 to D53, A53 and B54) sends nothing in Numeric Pad Function Mode, as it already did in Numeric mode; CTRL with A sends 01 in the same rig. Measured in RetroCore (`Nuget/RetroCore.Machines.TDV2200/tests/Tdv2200NumberPadCtrlTests.cs` in the RetroCore repository, run again here on 24 December 2026; RetroTerm commit d340ff22 has the same change). Until then the C library (`function_code` in `src/c/shared/terminal/keys_tdv.c`) and TypeScript (`getSequence` in `src/web/shared/keyboard/TDV2200KeyRegistry.ts`) sent the key's function code (A51: CSI 68 _), the same as without CTRL. Now `rt_keys_tdv_code` and `getSequence` send nothing; `src/c/tests/test_keys.c` (`test_pad_ctrl`) and `src/web/tests/unit/keyboard/tdv2200-pad-ctrl.test.ts` check every measured key. TypeScript also sent CR for CTRL with pad ENTER in Numeric mode; it sends nothing now, as the C library did. D54 stays open, above.

## Fixed on 12 December 2026, from the firmware

The firmware is the two ROMs in the TDV 2200/9 S base unit: U93 (`965090-24 -1-.27128`, at 0000h)
and U32 (`965094-24 -3-.2764`, at 8000h). They are kept outside this repository, in the Tandberg
ROM archive. The addresses below are in them.

- **"Who are you"** (`B-esc-Z`, `B-csi-c`, `B-csi-0c`, `B-esc-5A`, `B-c0-top-1B`,
  `B-c0-mid-1B`, `B-csi-63`). The real terminal gives no answer. The VT100 answer
  `ESC [ ? 1 ; 2 c`, which vttest needs, is now the switch `RtSwitches.answers_who` (setting
  `whoareyou = on`), off by default.
- **Privacy message** (`B-esc-5E`, `B-esc-privacy`). ESC ^ saves the cursor and moves it to row
  25 (2746). Each character moves it on (28F5). An ESC inside the message is dropped and the byte
  after it is text (28F8). ESC \ waits for the CLEAR key with the host's bytes held, and CLEAR
  puts the cursor back (2936, 2949).
- **CSI i** (`B-csi-69`). Prints the screen: CR, then each row followed by CR LF (U93 3526,
  U32 9923, 994B). It goes through the `print` callback. With no printer, or one that takes
  nothing, the terminal reads no host bytes until CLEAR, as the real one waits on its printer
  (99C6, 83E0). The programs give a printer that takes the bytes, so for them the terminal goes on.

The 23 cases in state A that this page listed on 9 December all pass now.
