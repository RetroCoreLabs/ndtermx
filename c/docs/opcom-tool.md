# The OPCOM tool

The OPCOM tool talks to the OPCOM console microcode of a Norsk Data ND-100 over the terminal's
line. It is the same tool in ndterm, ndtermx and ndtermx RP2350pc (shared code in `c/apps/common`).
It ports the OPCOM window of the RetroTerm C# program (`OpcomDebugWindow.axaml.cs` and
`RetroTerm.Core/Opcom/` in the RetroTerm repository) and adds a Debug page, a Code page and saving
memory to a file. Decided with Ronny on 13 December 2026.

The engine (`c/apps/common/opcom.c`, tested by `c/apps/tests/test_opcom.c`) is built. This page
is the screen.

## The machine states

| State | Meaning | What the tool can do |
|---|---|---|
| Stopped | OPCOM answers | everything |
| Speed loader | NDBoot runs at 170000 (loaded by fast load) | fast load, stop the speed loader; every other command shows a warning box |
| Running | a program runs (run, breakpoint, boot) | nothing: the tool has closed |

- The tool works only while the CPU is stopped. There is no Stop: once the CPU runs, OPCOM comes
  back only by a breakpoint hit or a reset.
- Run from, breakpoint, boot, and master clear + boot: the command is sent, the tool closes and
  the terminal is handed back to the user. A breakpoint hit stops in OPCOM; the user opens the
  tool again.
- After any start, every value (registers, internal registers, memory, code) counts as unknown:
  shown as `......` until the user presses Space.
- After a step, the working registers of all 16 levels (`0<17RD`) and STS and PVL are read again.
  Nothing is read by itself otherwise; there is no automatic refresh.
- The speed loader (NDBoot, `src/bootstrap.s` of the NDBoot repository) answers only W, R, G and P.
  To stop it, the tool writes WAIT (151000) at 171100 with W and jumps there with G: with the
  interrupt system off, WAIT stops the CPU and OPCOM answers again (nd100x `src/cpu/cpu_instr.c`,
  `do_wait`). Unverified on a real ND-100.
- F12 leaves the tool on any page. While the speed loader runs, F12 stops it first.

## The screen

- 80 x 25, the box over the terminal like the F12 menu.
- Top line, inverted: `OPCOM`, what happened last (`no answer` when the machine does not reply,
  `stepped to 170005`), `Speed loader` while it runs, and on the right when the page was read
  (`read 12:41:05`, `read after step`, `not read since start`).
- The chosen item is drawn black on white, in the list or in the page, whichever the keys go to.
- Left: the list of pages; Space there reads the page beside it. Right: the chosen page. A page the state does not allow is marked `.`.
- Bottom: the key bar, two inverted lines, the key on the first line and its word under it, for
  every key (F-keys, letters, Space, Return, arrows). Keys are named only there.
- No help sentences on any page. The only sentence is the warning box of the speed loader state.

## The pages

| Page | Shows | Keys |
|---|---|---|
| Debug | PIL (STS bits 8-11, nd100x `cpu_types.h` CURR_LEVEL) and PVL; the 8 registers of that level; step count, break address, run address; the words around P | Z step, B break, R run from, M master clear, E esc, Space read all |
| Registers | the 8 registers of all 16 levels (0-15) | arrows pick, Return read one, number Return set one, Space read all |
| Scratch | the 8 scratch registers R0 to R7 of all 16 levels, read with `0<17RDE`; read only (OPCOM manual: for debugging microprograms) | Space read all, arrows pick |
| Internal | the internal registers, one set for the CPU (no level): PANS STS OPR PSR PVL IIC PID PIE CSR ACTL ALD PES PCR PEA PANC IIE CCL LCIL UCIL LMP, and the panel pseudo register ACT, all read on Space; ALD decoded | arrows, Return read one, number Return set one (TRR), Space read all |
| Memory | 8 words per row | arrows, PgUp/PgDn 128 words, F address, Return read one, number Return set, Space read all |
| Code | one word per line: address, octal value, instruction | Up/Down line, PgUp/PgDn screen, F address, Return read one, number Return set, Space read all |
| IOX | device, read value, write value | R read, W write, number Return set |
| Boot | ALD now, boot device (ALD presets), [boot], [master clear + boot]; both ask "Boot from ...? Yes / Cancel" | Left/Right device, Return do |
| Files | file, format, word count, load and entry address, checksum, how (slow / fast), [load]; save memory from A to B as a BPUN file | Up/Down field, Left/Right change, Return do, Del cancel |
| Console | raw OPCOM: typed lines and answers, earlier lines | type, Up/Down earlier, Return send, Esc back |
| Log | every exchange | H hex, A auto-scroll, Del clear, F save to file |

Every deposit (memory, register, internal register, OPR) ends with CR while the CPU is stopped,
and with DEP only while it runs: "If the CPU is running, 'DEP' must be written between the number
and CR" (ND-06.015.02 ND-100 Functional Description, 7.2.3.3.2). RetroTerm measured CR in STOP
mode for memory and OPR on an ND-120/CX. BUS (what
the panel display shows) is left out: no program here draws the panel.

Editing a word (Memory, Code, registers): the first octal digit opens an edit line
`Edit <address>  old <value>  new <typed>`; Return writes and reads back, Esc cancels.

The instruction text on the Code page comes from nd100-dis, copied into `c/apps/common/nd100dis`
(its `SOURCE.md` names the commit), in ND-110 mode.

## Files and loading

- "Choose file" opens the existing file list (the Files page of the F12 menu) as a window over the
  tool: F9 stick / SD card, Up/Down, Return pick, Esc back. It is the same code, in a pick mode.
  ndterm and ndtermx list a folder of the PC.
- Formats: BPUN and a.out16 (RetroTerm `BpunFileParser.cs`, `Aout16FileParser.cs`).
- Slow load: word by word through OPCOM, with a progress bar (words, address, time left), Del
  cancels; the CPU stays stopped.
- Fast load: step 1 put the speed loader in through OPCOM (skipped when it is already there),
  step 2 send the file in checked blocks, step 3 read back and check; each step with a progress
  bar (words, block, time left, blocks sent again). Then the question
  "Start at <entry>? Yes / Cancel". Yes clears the screen, starts the program, closes the tool and
  hands the terminal back. Cancel stays in the tool with the speed loader running.

## Not on the screen

- RetroTerm's Pass-through (answers also drawn on the terminal): dropped, the tool covers the
  screen.
- Memory test (`bank#`) and examine mode (`E`): in the protocol, not in RetroTerm's window, not here.

## Unverified

- The BPUN checksum: RetroTerm adds the words; the ND-110 microcode notes say XOR.
- a.out16 sizes: words (RetroTerm) or bytes.
- The OPCOM commands that read STS and PVL, and how PVL holds the level.
- Stopping the speed loader with WAIT on a real ND-100.
