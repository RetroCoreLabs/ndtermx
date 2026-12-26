# TDV 2200/9 S terminal specification

A machine-readable description of what the Tandberg TDV 2200/9 S terminal (the Norsk Data
ND-320, with its 4580 keyboard) does. Every TDV 2200 emulator (RetroTerm, ndterm / ndtermx, the
nd-120 FPGA terminal and RetroCore itself) can test itself against the same data.

**`pc-keymap.json` is version 1.1.0**, generated on 2026-12-11: PC Tab is A49 (tab right), Ctrl+Tab
is F47, Backspace is E14 (DEL, 7F), and only the Left key is B47 (08). The measured files
(`keys.json`, `host-sequences.json`) did not change and are still version 1.0.0.

**Spec version 1.0.0**, generated on 2026-12-07 from RetroCore commit
`f313dfb0fc4be2817168b6efcb7be376b818d911`. The generator came in with RetroCore commit
`a7471a0a6`. When it ran, the package had one change not yet committed: the generator made its
output folders again just before writing. That change is RetroCore commit `49d4f1e95` and does
not change any value.

## Where the values come from

The values are **measured**, not typed in. RetroCore runs the terminal's real firmware (main
board U93 965090-24 and U32 965094-24, Rev. Lev. 24) and reads the 4580 keyboard's codes from
its real ROM (965313). The generator drives the terminal only through its real inputs:
keyboard line bytes, host line bytes and set-up menu keys. It reads only the terminal's real
outputs: bytes on the host line, the character and attribute memory, the cursor and the
rendered picture. Every case runs on its own freshly booted terminal.

Every entry says where it comes from in a `source` field:

| source | meaning |
|---|---|
| `firmware` | measured by running the 9 S firmware in RetroCore |
| `rom` | read from a ROM dump (keyboard tables, character ROM), or from the layout file that sits beside the dump |
| `manual` | quoted from the TDV 2200/9 user guide |
| `decision` | the owner's decision, not a property of the terminal |

The generator lives in RetroCore:
`Nuget/RetroCore.Machines.TDV2200/tests/Tdv2200SpecTests.cs`, test `GenerateTheTdv2200Spec`.
It is an explicit test and takes about 55 minutes. The key map and SPEC.md alone can be written again with `RegenerateTheTdv2200KeyMapAndSpecMarkdown` (about half a minute, needs the other spec files in its output folder). To regenerate everything, run the full test and copy its output
folder here. Two short tests in the same file check that the generator's way of driving the
terminal gives the same result as a real key press and a plain host send.

## Set-up states A and B

Two set-up switches on the Function Switches page change how the terminal behaves: Graphic
Rendition Mode and Extended Control Mode. Every case is measured in one of two states:

| State | Graphic Rendition | Extended Control | What it is |
|---|---|---|---|
| A | Attr. | Off | The factory set-up, "TDV 2115 compatible": function keys send single control bytes, and `ESC [` is not a sequence. The Online switch is on. Set-up bytes `00 8B 10 21 80 00 00 20 10 00 00`. |
| B | SGR | On | The 9 S's own full mode: CSI sequences, SGR attributes, and function keys send `ESC [ nn _`. Made in the terminal's own set-up menu; the set-up bytes the firmware then wrote (`00 8B 10 21 80 00 0A 20 10 00 00`) boot every state B case. |

**Owner's decision (2026-12-07): every TDV 2200 emulator starts in state B.** The real
terminal's factory set-up is state A. State A stays available, but B is the default.

## Files

| File | What it holds |
|---|---|
| `keys.json` | All 123 key positions of the 4580. For each: the legend, and the keyboard ROM's flag byte and codes. Then, for each state (A, B) and each modifier (plain, Shift, Ctrl, Ctrl+Shift, LOCK, CAPS): the bytes the keyboard sends, the bytes the terminal sends to the host, whether the key repeats when held, and any change on the screen. |
| `host-sequences.json` | 653 test cases for bytes from the host (249 in state A, 404 in state B). Each case starts from a screen erased with EM (19h) on a freshly booted terminal. It gives the bytes sent and what to expect: the screen cells that changed, the cursor position, and the bytes the terminal sent back. |
| `pc-keymap.json` | The owner's decision (2026-12-07, "RetroCore's map + nd-120's Alt keys") on which PC key presses which 4580 key: RetroCore's PC map, plus the nd-120 terminal's keys where they do not clash. The 12 PC keys the two maps give to different 4580 keys (F1-F8, F11, F12, Page Up, Page Down) are listed under `conflicts`, each decided for RetroCore. |
| `font/u63-block0.json` | The first 4 KB of the U63 character ROM: 256 glyphs of 16 bytes each, 14 scan lines used, bit 7 is the leftmost dot. It also says how the 9th dot column is handled. |
| `font/reference-images.json`, `font/png/` | Reference pictures from the RetroCore screen: each attribute, both blink phases, double width, and both cursor types (line and block). Each comes with its pixel size and the cells it shows. Cells are 8 x 14 pixels. |
| `tdv2200-spec.schema.json` | A JSON Schema covering every JSON file here. |
| `SPEC.md` | Readable tables that the generator makes from the JSON. Never edit it by hand. |

### Numbers and bytes

- A byte sequence is written as two-digit hex numbers separated by spaces, for example
  `"1B 5B 31 36 5F"`. An empty string means no bytes.
- In `keys.json`, `hostBytes: null` means the keyboard sends nothing for that key in that state
  (the ROM has no code for it). `hostBytes: ""` means the keyboard sends bytes but the terminal
  sends nothing to the host.
- A screen cell is `{row, col, char, attr}`: rows 0-24 from the top, columns 0-79, and the
  character code and attribute byte in hex, exactly as the terminal stores them.
- The low four bits of the attribute byte are what the U55 attribute PROM reads: 1 inverse,
  2 low intensity, 4 underline, 8 blink, E double width, F invisible. The upper four bits are
  stored too; `ESC A` to `ESC L` set them. What they change in the picture is not known yet.
- A cleared screen holds character 00 with attribute 00 in every cell.

## How an emulator tests itself against it

```
for each key in keys.json.keys:
    for each case in key.cases:
        if case.hostBytes is null: continue             # the keyboard sends nothing
        emu = new terminal in set-up state case.state
        press key.position with case.modifiers          # or feed case.keyboardBytes to the
                                                        # emulator's keyboard input
        wait until the emulator's host output is quiet
        assert host output == case.hostBytes

for each case in host-sequences.json.cases:
    emu = new terminal in set-up state case.state
    emu.receive(19h)                                    # EM: erase the screen
    before = emu.screen
    emu.receive(case.hostBytes)
    changed = cells that differ between before and emu.screen
    assert changed == case.expected.cells               # compare attr too if modelled
    assert emu.cursor == (case.expected.cursor.row, case.expected.cursor.col)
    assert emu.sentToHost == case.expected.terminalSent
```

Start every case from a fresh terminal. Some cases leave the terminal in a changed state: for
example, the privacy message `ESC ^ ... ESC \` stops all further host text until the operator
clears it.

## What is not in this spec

- The meaning of the attribute byte's upper four bits, and the character ROM above 1000h
  (accented letters), are not decoded.
- What the real board shows in the 9th dot column is not measured; RetroCore does not draw it.
- Timing is not covered: when the bytes arrive is not part of a case, only which bytes.
  The keyboard's repeat timing is in the RetroCore keyboard notes.
- The graphics board (TD720) and the printer line are not covered.
- The programmable keys P1-P8 are empty after power-on; what they send once programmed is
  not measured.
