# The OPCOM tool

The OPCOM tool talks to the OPCOM console microcode of a Norsk Data ND-100 over the terminal's
line. It is the same tool in ndterm, ndtermx and ndtermx RP2350pc (shared code in `src/c/shared/ui`).
It ports the OPCOM window of the RetroTerm C# program (`OpcomDebugWindow.axaml.cs` and
`RetroTerm.Core/Opcom/` in the RetroTerm repository) and adds a Debug page, a Code page and saving
memory to a file. Decided with Ronny on 13 December 2026.

The engine (`src/c/shared/ui/opcom.c`, tested by `src/c/tests/apps/test_opcom.c`) is built. This page
is the screen.

## The machine states

| State | Meaning | What the tool can do |
|---|---|---|
| Stopped | OPCOM answers | everything |
| Speed loader | NDBoot runs at 170000 (started with [ start ] or S on the Files page, or before a fast upload or download) | through the loader's W, R and G: Memory and Code (read, read one, write), Debug Run from (GO), Files (fast load, download), stop the speed loader; Log. Every other page shows a warning box when opened |
| Running | a program runs (run, breakpoint, boot) | nothing: the tool has closed |

- The tool works only while the CPU is stopped. There is no Stop: once the CPU runs, OPCOM comes
  back only by a breakpoint hit or a reset.
- Run from, breakpoint, boot, and master clear + boot: the command is sent, the tool closes and
  the terminal is handed back to the user. A breakpoint hit stops in OPCOM; the user opens the
  tool again.
- After any start, every value (registers, internal registers, memory, code) counts as unknown:
  shown as `......` until the user presses Space.
- After a step, the working registers of all 16 levels (`0<17RD`) and STS and PVL (`I1/`, `I4/`)
  are read again.
  Nothing is read by itself otherwise; there is no automatic refresh.
- One memory store for the Memory, Code and Debug pages (decided by Ronny, 22 December 2026,
  `src/c/shared/ui/nd_memory.c`): a word read or written on one page is known on the other, also
  on the Code page after a read on the Memory page with nothing sent. The Debug page shows the
  words around P (P-3 to P+4) from the same store once P is known. Every read puts its words
  in (OPCOM reads and dumps, the words around P on the Debug page, the speed loader's READ,
  downloads), and every write once it is taken (a page's edit, a slow upload's deposits, the
  speed loader put in at 170000, a fast upload's W blocks when ACKed, WAIT at 171100 when the
  loader is stopped). A read again overwrites. What forgets:
  - an upload, slow or fast: the words of its range, when it begins (the rest stays);
  - all words: any start (Run from, break, boot, GO), a step, a master clear, ESC, the start
    and the stop of the speed loader, and a line typed on the Console page (the tool does not
    parse it, so it cannot tell what it changed).
  The store keeps 32 blocks of 64 words (2048 words, 4616 bytes of RAM); when all are in use
  the block filled longest ago is taken for a new address. Moving a page or giving it a new
  address shows what the store knows there at once.
- The speed loader (NDBoot, `src/bootstrap.s` of the NDBoot repository) answers only W, R, G and P.
  To stop it, the tool writes WAIT (151000) at 171100 with W and jumps there with G: with the
  interrupt system off, WAIT stops the CPU and OPCOM answers again (nd100x `src/cpu/cpu_instr.c`,
  `do_wait`). Unverified on a real ND-100.
- F12 leaves the tool on any page. While the speed loader runs, F12 stops it first.
- While the speed loader runs (decided by Ronny, 21 December 2026):
  - Memory and Code: Space reads the page with one READ (R) per up to 128 words; Return reads
    one word with READ 1; a value and Return writes the word with WRITE (W), numbered 1, 2, 3 ...
    (the loader only echoes the number and keeps it as lastok, PROTOCOL.md 5A.2), then reads it
    back. The words come on the page and the bar under the box as they arrive; a READ whose echo
    or CRC is wrong, or that gets no answer, leaves its words unknown.
  - Debug: only Run from (R): GO (G) to the address; when the loader takes it the tool closes as
    after a start. Step, break, master clear, ESC and Space need OPCOM and are not offered.
  - Files: every upload and download goes through the loader by itself; a download reads with
    READ, 128 words a frame.
  - One request to the loader at a time: send, wait for its answer, then the next (the loader lost
    frames sent while it was busy, ND-120 at 115200, 21 December 2026). A NAK or an answer that
    cannot be read sends the same frame again, five times in a row at most. Every request has a
    timeout (3 s, a READ 10 ms a word more); then the top line says `no answer from the speed
    loader` and the state stays Speed loader.

## The screen

- 80 x 25, the box over the terminal like the F12 menu.
- Top line, inverted: `OPCOM`, what happened last (`no answer` when the machine does not reply,
  `stepped to 170005`), `Speed loader` while it runs, and on the right when the page was read
  (`read 12:41:05`, `read after step`, `not read since start`).
- The chosen item is drawn black on white, in the list or in the page, whichever the keys go to.
- Left: the list of pages; Space there reads the page beside it. Right: the chosen page. A page the state does not allow has no mark in the list (Ronny, 21 December 2026); it shows a warning box when opened. The names never move.
- While a page is read, it fills as the values come: Registers and Scratch a level when its 8
  values are in, Int read register by register, Memory and Code word by word. A bar under the
  box shows how many of the values have come.
- Bottom: the key bar, two inverted lines, the key on the first line and its word under it, for
  every key (F-keys, letters, Space, Return, arrows). Keys are named only there.
- No help sentences on any page. The only sentences are the warning box of the speed loader state
  and the slow warning of the Files page (both asked for by Ronny).

## The pages

| Page | Shows | Keys |
|---|---|---|
| Debug | PIL (STS bits 8-11, nd100x `cpu_types.h` CURR_LEVEL) and PVL; the 8 registers of that level; step count, break address, run address; the words around P | Z step, B break, R run from, M master clear, E esc, Space read all |
| Registers | the 8 registers of all 16 levels (0-15) | arrows pick, Return read one, number Return set one, Space read all |
| Scratch | the 8 scratch registers R0 to R7 of all 16 levels, read with `0<17RDE`; read only (OPCOM manual: for debugging microprograms) | Space read all, arrows pick |
| Int read | the 16 internal registers by examine code 0-17 octal: PANS STS OPR PSR PVL IIC PID PIE CSR ACTL ALD PES PCR PEA spare spare (ND-06.015.02 7.2.3.3.1); read only; ALD decoded | Space read all (`IRD`), arrows pick, Return read one (`I<code>/`, not a spare) |
| Int write | the deposit codes without the spares: PANC STS LMP PCR IIE PID PIE CCLR LCILR UCILR ECCR (ND-06.015.02 7.2.3.3.2); the last value the tool wrote, `......` when none; nothing is read | arrows pick, number Return write (`I<code>/` then the value) |
| Memory | 8 words per row | arrows, PgUp/PgDn 128 words, F address, Return read one, number Return set, Space read all |
| Code | one word per line: address, octal value, instruction | Up/Down line, PgUp/PgDn screen, F address, Return read one, number Return set, Space read all |
| IOX | device, read value, write value | R read, W write, number Return set |
| Boot | ALD now, boot device (ALD presets), [boot], [master clear + boot]; both ask "Boot from ...? Yes / Cancel" | Left/Right device, Return do |
| Files | UPLOAD: file, [choose file], format, words, load and start address, checksum, [upload]; DOWNLOAD: from, to, name, [download]; then the speed loader line, the running job and how the last job ended (see "Files and loading") | Up/Down field, Return do, 0-7 Return set from/to, S start/stop the speed loader, Del cancel, Esc list |
| Console | raw OPCOM: typed lines and answers, earlier lines | type, Up/Down earlier, Return send, Esc back |
| Log | `To file: on/off`, then every exchange | H hex, A auto-scroll, Del clear, F save to file, L log to file on/off |

Every deposit (memory, register, internal register, OPR) ends with CR while the CPU is stopped,
and with DEP only while it runs: "If the CPU is running, 'DEP' must be written between the number
and CR" (ND-06.015.02 ND-100 Functional Description, 7.2.3.3.2). RetroTerm measured CR in STOP
mode for memory and OPR on an ND-120/CX. BUS (what
the panel display shows) is left out: no program here draws the panel.

Internal registers (ND-06.015.02 ND-100 Functional Description, 7.2.3.3):

- A deposit follows the examine of the same code, so the value OPCOM shows after `I<code>/` on
  the Int write page is that of the examine register of that code, not of the register written.
  The example of the manual: `I12/ 021540 20044` shows ALD and writes UCILR.
- `IRD` prints 16 values (7.2.3.3.3). RetroTerm measured 15 on an ND-120/CX; a dump that brings
  only 15 and goes quiet ends with those, the 16th left unknown.
- The panel's ACT pseudo register is not read: on the real ND-120 `ACT/` got no answer (no
  response for 2000 ms, 20 December 2026).
- Log to file (L on the Log page): each new text line of the log, not the bytes of the hex view,
  is added to the end of `OPCOM.LOG`, on a PC in the folder of the file list, on the RP2350pc on
  the USB stick or card. F writes the log shown as `OPCOM.LOG` anew, in the same place.

Editing a word (Memory, Code, registers): the first octal digit opens an edit line
`Edit <address>  old <value>  new <typed>`; Return writes and reads back, Esc cancels.

The instruction text on the Code page comes from nd100-dis, copied into `src/c/shared/ui/nd100dis`
(its `SOURCE.md` names the commit), in ND-110 mode.

## Files and loading

Decided by Ronny, 21 December 2026. There is no slow/fast choice: the state decides.
While the speed loader runs every upload and download goes through it, fast; while it does not,
through OPCOM, slow.

The page (layout A of the Files page review):

| Row | Shows |
|---|---|
| 0-5 | `UPLOAD`: File and [ choose file ], Format and Words, Load at and Start at, Checksum, [ upload ] |
| 7-11 | `DOWNLOAD`: From, To and its word count, Name, [ download ] |
| 12 | `Speed loader: off  [ start ]` or `Speed loader: version N at 170000  [ stop ]` |
| 13-15 | the job that runs: what and its step, its bar, words, block, time left, blocks sent again |
| 16 | while the speed loader is used: bytes sent and received on the line, and its last answer |
| 17 | `Last`: how the last upload, download, start or stop ended |

- Left and Right change no value on this page and never leave it; Esc goes back to the list.
- "Choose file" opens the existing file list (the Files page of the F12 menu) as a window over the
  tool: F9 stick / SD card, Up/Down, Return pick, Esc back. It is the same code, in a pick mode.
  ndterm and ndtermx list a folder of the PC.
- Formats: BPUN and a.out16 (RetroTerm `BpunFileParser.cs`, `Aout16FileParser.cs`).
- [ start ] (or S): put the speed loader in through OPCOM (skipped when its words are there
  already), start it at 170000 and PING it, with the bar. [ stop ] (or S): WAIT written at 171100
  and jumped to (see "The machine states"); the tool stays open.
- Slow upload: word by word through OPCOM, with a bar (words, address, time left), Del cancels;
  the CPU stays stopped. Slow download: dumps of 128 words through OPCOM.
- Slow, more than 512 words: the [ upload ] or [ download ] row shows
  `slow: about M:SS, speed loader is faster`, and the button asks
  "Slow: about M:SS. Start the speed loader first?" Yes starts the loader, then the job goes
  fast by itself; Cancel goes on slow; Esc closes the box and does neither. The time is the
  words times the time a word took in the last slow job of the same kind; before one has run,
  an estimate from the characters on the line at 9600 baud: 30 ms a word for an upload, 9 ms
  a word for a download (`SLOW_UP_US`, `SLOW_DOWN_US` in `opcom_tool.c`; not measured).
- Fast upload: step 1 put the speed loader in (skipped when it runs), step 2 send the file in
  checked blocks. No read back: on the ND-120 the speed loader gave no answer to READ after an
  upload and the check waited for ever (21 December 2026, cause not found yet). The blocks go
  one at a time; a NAK, an unreadable
  answer or no answer sends the same block again (a block carries its address, so twice does no
  harm, PROTOCOL.md 7.2), five times in a row at most. Then the question
  "Start at <entry>? Yes / Cancel". Yes clears the screen, starts the program, closes the tool and
  hands the terminal back. Cancel stays in the tool with the speed loader running.
- Fast download: READ, 128 words a frame (see "The machine states").
- While the speed loader is used (start, upload, download, stop) row 16 shows the bytes sent and
  received on the line for it and the loader's last answer (`last ACK W 000003`: ACK or NAK, the
  letter, the first word), so a stuck transfer shows where it stopped.

## Not on the screen

- RetroTerm's Pass-through (answers also drawn on the terminal): dropped, the tool covers the
  screen.
- Memory test (`bank#`) and examine mode (`E`): in the protocol, not in RetroTerm's window, not here.

## Unverified

- The BPUN checksum: RetroTerm adds the words; the ND-110 microcode notes say XOR.
- a.out16 sizes: words (RetroTerm) or bytes.
- How PVL holds the level.
- What OPCOM answers after a deposit typed with DEP while the CPU runs (taken to be as after CR).
- Whether `IRD` prints 15 or 16 values on the real ND-120.
- Stopping the speed loader with WAIT on a real ND-100.
- The slow times per word (30 ms upload, 9 ms download): estimates from the characters on the
  line at 9600 baud, not measured; a faster line makes the warning too long.
- The Files page with the speed loader button and the question before a long slow job: tested
  only against the fake loader in `src/c/tests/apps/test_opcom.c`.
- Memory, Code, download and Run from through the speed loader: tested only against a fake
  loader in `src/c/tests/apps/test_opcom.c`, not on a real ND-100 or ND-120.
