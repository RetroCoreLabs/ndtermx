# TDV 2200/9 S spec: cases the C library fails

Every case of `spec/tdv2200/` (version 1.0.0) is run by `c/tests/test_tdv_spec.c`. A failing case
fails the test by its id, with no tolerance count (Ronny, 8 December 2026). The one exception is
a short list of cases where the library differs from the measured terminal on purpose, each with
Ronny's decision (12 December 2026). Such a case is not counted as failed, but it must keep
failing: if it starts to pass, the test fails and says so, so the change is seen.

State on 12 December 2026:

    ./c/build/tests/test_tdv_spec

```
keys.json             1142 run,  1142 passed,     0 failed
host-sequences.json    653 run,   653 passed,     0 failed
pc-keymap.json         117 run,   117 passed,     0 failed
differs on purpose: B-esc-23-36 (still differs)
```

## Open: not settled by any source

| case | what is missing |
|---|---|
| CTRL with a key of the numeric pad (A51 to D54, or the PC pad) in Numeric Pad Function Mode | The C library (`function_code` in `c/src/keys_tdv.c`) and TypeScript (`getSequence` in `src/keyboard/TDV2200KeyRegistry.ts`) both send the key's function code (A51: CSI 68 _), the same as without CTRL, so `c/tests/test_keys.c` sees no difference. Nothing measured says so: `spec/tdv2200/keys.json` measured states A and B only, without Function mode. The 4580 keyboard ROM 965313 has no CTRL code for these keys (keys.json `rom.ctrl` empty, and in states A and B they send nothing with CTRL), which suggests that the keyboard sends the terminal nothing and so the terminal sends nothing in Function mode too; whether the terminal changes what the keyboard sends in Function mode is not known. Needs: the case measured on the 9 S firmware (CTRL with A51 with Function mode on). Found 23 December 2026. |

## Differs on purpose

| id | why |
|---|---|
| `B-esc-23-36` | ESC # 6. The TDV stores a double-width row as character, space, character, space over all 80 cells, with attribute 0Eh and the cursor column doubled (U93 279A-2845). The library keeps 40 cells and a double-width row flag. On the screen the two look the same, so changing the storage and every screen drawer gains nothing (Ronny, 12 December 2026). |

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
