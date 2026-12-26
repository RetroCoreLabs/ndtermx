# Plan: two terminal programs on the C library

All paths are relative to the repository root.

Goal: two C programs that test the library in `src/c/` and are useful on their own.

- `ndterm` runs inside a normal shell window and draws with ANSI codes and Unicode.
- `ndtermx` opens an SDL 2 window of 80 x 25 drawn with the TDV ROM font, with a status bar and
  a connect box.

Both connect by telnet, serial port and SSH, take the same command line, and send the special
TDV keys (HJELP, SLUTT and the others) with ALT. Linux under WSL first, then Windows and Mac.

Command line of both:

```
ndterm|ndtermx [-m tdv2200|vt100] [-l no|sv|de|us...] [URL | host[:port]] [--telnet|--ssh|--serial]
```

Rules for all new C code: the house C standard (ASCII only, braces on their own line, 100
columns, `static` for everything that is not part of a module's interface, brackets in mixed
expressions, parameter checks in public functions, Doxygen blocks in headers).

Order of work, decided 4 December 2026: bugs first, then cleanup that makes the code correct,
then features. So the differences with the C# emulator are read and the bugs fixed (phase 1),
then the older library code is brought up to the house C standard (phase 2), and only then
comes the first feature (phase 3). The shell program is built before the window program.

## Phase 0 - library gaps and first check (done)

- [x] TDV character sets 2 and 3 come out as Unicode (`src/c/shared/terminal/tdv_sets.c`)
- [x] `rt_screen_text` gives the screen or a selection as UTF-8 text
- [x] Scroll left and right (SL, SR) as the ND-1200 manual 5.69 and 5.70
- [x] Second screen (modes 47, 1047, 1049) and erase 3 as the C# emulator
- [x] Screens compared by machine with the C# emulator: `src/c/tests/cases-csharp.txt`,
      472 cases, 431 equal, 41 listed in `src/c/tests/known-differences-csharp.txt`
- [x] Top `Makefile`: `c`, `c-test`, `c-release`, `c-sanitize`, `c-clean`
- [x] `c-library` job in `.github/workflows/ci.yml` (written, never run on GitHub)
- [x] House C standard applied to the lines changed in this phase

## Phase 1 - the differences with the C# emulator read, bugs fixed

Before anything else. Where the manual decides against the C library it is a bug and is fixed
here, with a test.

- [x] Every entry of `src/c/tests/known-differences-csharp.txt` (41) read against the 2215 manual
      (8.4 to 8.7, 7.9.3) and the ND-1200 manual (5.40, 5.44, 5.49). Result: in all 41 the C
      library does what the manual says; no bug found, no code changed. Each line of the file
      now names the manual section and what the C# emulator does.
- [x] Keyboard tables compared with C# by machine: `src/c/tests/keys-csharp.txt` (10205 answers,
      written by `CParityCases --keys`) and the new test `src/c/tests/test_keys_csharp.c`. All
      equal; `src/c/tests/known-differences-keys-csharp.txt` is empty.
- [x] List for the people who work on the C# emulator and TypeScript: the reasons in
      `src/c/tests/known-differences-csharp.txt` and `src/c/tests/known-differences.txt`
- [ ] When the work on the C# emulator is finished: write `src/c/tests/cases-csharp.txt` and
      `src/c/tests/keys-csharp.txt` again with the `CParityCases` tool of the C# repository and
      read only the entries that moved

Left open in this phase:

- Two of the 41 rest on a reading and not on the words of the manual: `CSI 1;1;24;80 v`
  (the manual gives NDRREC one value; the C library reads the first) and `CSI 5;20 s` at
  column 20 (5 characters into 1 column is taken as "meaningless" and ignored).
- What the C# TDV keyboard sends for a PC key is not compared by machine: that answer depends
  on the key bindings in the settings of the user. `src/c/tests/test_keys.c` holds it by hand.

## Phase 2 - older library code up to the house C standard

Renames, brackets and layout only; no change of behaviour. `make c-test` after every todo. Each
todo is a commit of its own, so that a rename can be told apart from a change of logic.

Counted on 4 December 2026, over `src/c/shared/terminal`, `src/c/shared/terminal/include`, `src/c/tests`, `src/c/examples` and `src/c/tools`
without the generated files (`font_tdv2200.c`, `font_vt100.c`, `keys_labels.c`,
`keys_expected.h`, `keys_places.h`):

| Rule | Found |
|---|---|
| Warning set of the standard (1.3) | already on in `src/c/CMakeLists.txt`; the build has 0 warnings |
| Non-ASCII bytes, tabs, trailing blanks (1.5) | 0 |
| Banned functions (8.4); `printf` or `exit` in the library (7.4, 9.4) | 0 |
| Layout by `clang-format` (2.x) | 179 lines in 18 files; most in `shared/terminal/render.c` (49) and `tests/test_keys.c` (36) |
| Lines over 100 columns (2.3) | 3: `shared/terminal/include/retroterm/rt_keys.h` 296, `tests/test_keys.c` 480, `tests/test_tdv.c` 676 |
| Global data without `g_` (3.3) | 8, all declared in `shared/terminal/keys_internal.h` and `shared/terminal/font_internal.h`, none in a public header: `rt_key_defs`, `rt_key_def_count`, `rt_key_aliases`, `rt_key_alias_count`, `rt_label_rows`, `rt_label_row_count`, `rt_font_tdv2200`, `rt_font_vt100` |
| Brackets around each side of `&&` and `\|\|` (6.2) | about 200 lines in 17 files of `src/c/shared/terminal` (rough count by pattern); none found in arithmetic |
| Function size and parameters (7.1) | 1: `rt_render_paint` has 8 parameters, the limit is 6 |
| Functions that could be `static` (4.6) | 0 found by `clang-tidy` |
| Parameter checks in the 58 public functions (7.5) | not counted yet |

- [x] Add `src/c/.clang-format` that matches the standard
- [x] Count the breaks per rule before changing anything (table above)
- [x] The 8 global tables have the `g_` prefix; `tools/gen-keys.mjs` and `tools/gen-fonts.mjs`
      write them so
- [x] Brackets: 879 places by a script that reads the syntax tree of clang, 7 by hand, and
      `examples/sdl3/main.c` by hand (SDL 3 is not installed here, so that file is not
      compiled here). Of the 34 files compiled before and after, 33 gave the same code byte for
      byte; the other differs in the text of one test message.
- [x] Layout: `clang-format` over all hand-written files, the long lines wrapped; the library
      compiles to the same code
- [x] `rt_render_paint` takes selection, time and drawn parts in one `RtPaint` struct: 5
      parameters
- [x] Parameter checks: 26 of the 58 public functions took a pointer without a check; none
      crashes on NULL now. The headers say what each gives, and `tests/test_arguments.c` calls
      all of them with NULL (also run once under the address sanitizer)
- [x] All 58 public functions have their Doxygen block
- [x] The warning flags are in one place (`rt_warnings` in `src/c/CMakeLists.txt`), only for gcc
      and clang, and now also on all tests, tools and examples; 0 warnings
- [x] `CHANGELOG.md` names the public changes (`rt_render_paint`, NULL pointers)

Not touched: the generated files and the ROM font data, apart from the name of a table.

## Phase 3 - connections library `rtnet` (Linux)

- [x] `src/c/shared/net/include/rtnet/rt_conn.h`: open by address, read without waiting, write, break,
      resize, close, the descriptor to wait on, state with bytes sent and received
- [x] `src/c/shared/net/conn.c`: reads `host:port`, `[::1]:2323`, `user@host` for SSH and a device with
      speed and frame for serial; the kind comes from --telnet, --ssh or --serial
- [x] `src/c/shared/net/tcp_posix.c`, `line_posix.c`: sockets that do not wait, connect with a time
      limit, every address of a name tried, no SIGPIPE
- [x] `src/c/shared/net/telnet.c` and `rt_telnet.h`: the four options of `TelnetConnection.cs`
      (terminal types "TDV2200" and "VT100", as `ConnectionFactory.WireTerminalType` passes
      them). Different on purpose and said in the header: commands cut by the network are put
      together; the type is sent on SEND (RFC 1091); no answer to an option that already is
      (RFC 1143)
- [x] `src/c/shared/net/serial_posix.c`: termios, raw, speeds 50 to 230400, 5 to 8 data bits,
      parity, 1 or 2 stop bits, break
- [x] Tests: `src/c/tests/net/test_telnet.c` (10 tests, every cut of a stream), `test_conn.c`
      (addresses, telnet over a local socket, serial over a pseudo terminal pair)
- [x] `src/c/CMakeLists.txt` adds `net` on UNIX systems
- [x] README: what was seen of the serial ports of WSL 2 (`/dev/ttyS0` to `S7` are
      `PORT_UNKNOWN`, root only); usbipd is installed, not tried

## Phase 4 - `ndterm`

- [x] `src/c/shared/ui/`: `session.c` (terminal + connection + keys, written new on `rt_conn.h`;
      `src/c/examples/common/host.c` still has its own key code for a local command),
      `options.c` (command line), `version.h.in` (version of `package.json`, commit, date)
- [x] `src/c/ndterm/ansi_out.c`: changed rows only, cursor address, attributes, colours,
      line sizes, characters as UTF-8; U+FFFD where a TDV picture has no Unicode character,
      control characters of the screen as their pictures U+2400 to U+2421
- [x] `tty_posix.c`: raw mode, second screen on start, all restored on exit, SIGTERM and SIGHUP
- [x] `keys_in.c`: ESC + letter is ALT + letter (Alt+H HJELP, Alt+S SLUTT, ...); a lone ESC is
      sent after 50 ms
- [x] `menu.c`: F12 opens a box (Ronny, 4 December 2026; it replaced the Ctrl+] typing line):
      connect / disconnect, TDV 2200 or VT100, keyboard language, send a TDV key, send break,
      show and change the ALT keys, quit. English text. Choices kept in
      `~/.config/ndterm/ndterm.ini` (`src/c/shared/ui/settings.c`); the command line wins.
      Ctrl+] now goes to the host
- [x] Status line on row 26: program and version, address, bytes sent and received, lamps,
      key hint
- [x] With no address: the menu opens on its connect page
- [x] Test `src/c/tests/apps/test_apps.c`: the ANSI output fed into a VT100 terminal of the library
      gives the same text; command line, key decoder and key menu
- [ ] By hand (Ronny): against the RetroTerm TestServer on port 2323, its TDV 2200 menu and its
      key detection menu; against SINTRAN on nd100x. Not run: the program has only been built
      and its parts tested

## How every step is finished (Ronny, 4 December 2026: "finish all phases with high quality")

A step is done only when all of these hold; a step that fails one is not reported as done.

- Release build (`make`) and debug build (`make debug`): 0 warnings each. The release build
  finds warnings the debug build does not (4 were found that way on 4 December 2026).
- `make c-test`: all tests pass; every new feature has its own test. A drawn result is tested
  on its pixels or its geometry, not only by "it ran".
- `make c-sanitize` at the end of each phase.
- clang-format clean; the house C standard; ASCII only; the source of each fact in a comment
  (manual section, the C# file and routine, or a measurement).
- A feature copied from RetroTerm is copied from its code, read first, and the C# file is named
  in the comment. Nothing is drawn or named from memory.
- Ronny runs the programs; the session says exactly what to look at.

## Phase 5 - `ndtermx`

Done:

- [x] `src/c/ndtermx/main.c`: 80 x 25, ROM font, resizable, the picture keeps its shape
- [x] Status bar: status line of `common/app.c` that fits the width (parts drop out whole),
      separators drawn as lines, round tx and rx lamps; buttons Menu, Keyboard, Disconnect, Quit
- [x] F12 menu shared with `ndterm`; Clear screen; Config keys (ALT keys, Home ... F11, Shift+F1
      ... F11); hosts; statistics; window icon
- [x] Drawn TDV keyboard with F11; drawn again when the language or a lamp changes
- [x] EXP, APP, BUSY and MSG only on the drawn keyboard (Ronny, 4 December 2026)

To do, in the order Ronny chose on 4 December 2026 (font and size first):

1. [x] **TrueType on the keyboard (SDL2_ttf).** Done: ce6cb28, cc3a945, d1321af. SDL_ttf
       2.24.0 is the submodule `src/c/external/SDL_ttf` with its own FreeType, built static. The library keeps `rt_vk_render` (ROM font) for
       the examples and sintranx. ndtermx draws the key faces itself from the geometry of
       `rt_vkeyboard_key` and `rt_vkeyboard_lamp`, the text with SDL2_ttf, so a label is never
       cut: the size is chosen per key so the longest label fits its key.
       - SDL2_ttf 2.0.18 is here with a static library (`libSDL2_ttf.a`), so ndtermx stays one
         file; in CI from apt, MSYS2 (`mingw-w64-x86_64-SDL2_ttf`), Homebrew (`sdl2_ttf`) and the
         BSD packages.
       - The font is a free font file copied into the repository with its licence (DejaVu Sans,
         licence allows it) and built into the program, so nothing is looked up at run time.
       - Test: every label of every language fits its key at the smallest size.
2. [x] **Keyboard that can be resized.** Done: d1321af. Drawn at its pixels in the window;
       smallest 48 percent (757 pixels), measured as the smallest where every label fits. The keyboard follows the width of the window at any
       size, not only whole steps; the screen above keeps its shape. A minimum size where the
       smallest label is still readable, measured.
3. [x] **Pressed keys shown, as RetroTerm.** Done: 14674d9 (library, test), and the ndtermx
       commit after it. Ronny to check by hand. Copied from `MirrorKeyEvent` in
       `RetroTerm.Desktop/Controls/VirtualKeyboardPanel.axaml.cs` (read 4 December 2026):
       - a key of the PC lights every TDV key it reaches: by the key bindings (here `rt_keymap`:
         ALT slots and plain slots) and by the direct match of the PC key (here
         `rt_keys_find_host`); SHIFT and CTRL alone light the TDV SHIFT and CTRL;
       - lit until the key is let go; a timer of 2000 ms puts all lit keys back in case the
         key-up was lost (Alt+Tab), as `EnsureMirrorReleaseTimer`;
       - colours of the C# brush sets (normal / pressed): white 245,245,240 / 200,200,195,
         orange 230,195,120 / 190,155,80, brown 170,130,85 / 130,90,50.
       - Test: a PC key lights the expected TDV keys, and the timer puts them back.
4. [x] **The TDV keyboard also in VT100 mode** (done: b2a8de7 library and test, and the ndtermx
       commit after it) (Ronny, 4 December 2026: no VT100 keyboard for
       now). It shows where the special characters are when the PC keyboard has another
       layout: a key that types a character types it on the VT100 (as `session_text`); a key
       with no VT100 meaning (HJELP, PUSH keys) sends nothing. The C# RetroTerm has no VT100
       keyboard either (searched 4 December 2026: only `TDV2200KeyVisualRegistry`).
5. [x] **Colours.** Done: 9098c73, d17ded1 (library, menu, settings), d1321af (ndtermx). In the library: the phosphor set (green, amber, white on black, the green of
       the C# RetroTerm) and own colours as hex; a menu page and the settings file in ndtermx;
       shared with sintranx.
6. [x] **TrueType on the screen (was phase 8).** Done: 6e9d7d2 (library), 8a58165 (setting,
       option, menu row), and the ndtermx commit after them. `--font FILE.ttf` and a menu choice; drawn at
       the size of the window; cells without a Unicode character still from the ROM font.
7. [x] `--shot` writes the picture; compared with `rt_dump` of the same bytes. Done: 67faddd
       (--feed, --shot), and the ndtermx commit after it; CTest "shot".
8. [ ] By hand (Ronny): the TestServer of RetroTerm and SINTRAN on nd100x, keys HJELP, SLUTT,
       PUSH keys.

## Phase 5b - AI access to ndterm

- [x] MCP tools with the names and arguments of the C# RetroTerm MCP server that ndterm can
      carry out: terminal_connect, terminal_send, terminal_sendkey, terminal_readscreen,
      terminal_waitfor, terminal_disconnect
- [x] terminal_readscreen gives per row the line size and runs of attributes, the cursor, the
      lamps; a TDV picture without Unicode as its character set and code
- [x] Over HTTP on 127.0.0.1 while the window is drawn, as the C# RetroTerm (port 5715), so
      Ronny can watch what the AI does (Ronny, 4 December 2026; this replaces stdio). Done:
      6d55650, d450699, 5c5d7df. The port is given with --mcp PORT; there is no default port
      (5715 is that of the C# RetroTerm). ndtermx waits at most 10 ms per loop, so it serves
      MCP without a change.

## Phase 6 - SSH

- [x] git submodule `src/c/external/libssh2`, built by CMake with its tests and examples off (69cda1c,
      libssh2 1.11.1)
- [x] `src/c/shared/net/ssh.c`: password and key file; the host key kept in a file and asked about on
      first contact: in the status line of `ndterm`, in a box in `ndtermx` (69cda1c, 8212c21,
      and the ndtermx commit after them). Not yet tried against a real SSH server.
- [ ] CMake option `RT_SSH=OFF` builds without it; the CI builds it on every system

## Phase 7 - Windows, Mac and the BSDs (built in GitHub, no cross build; Ronny)

- [x] Windows code: `src/c/shared/net/tcp_win.c`, `serial_win.c`, `src/c/ndterm/tty_win.c` (cc9639f)
- [x] `.github/workflows/build-release.yml`: Linux x64 and arm64, Windows x64 (MSYS2), macOS,
      FreeBSD, NetBSD, OpenBSD; artifacts; a release from a tag v*
- [x] SDL built into ndtermx, one file per system (2260974)
- [ ] First run after Ronny pushes: fix every failure until all seven builds are green. The
      Windows code has never been compiled; the BSD package names are not checked.
- [ ] By hand on Windows (Ronny): ndterm in Windows Terminal, ndtermx, a COM port

## Phase 8 - Tektronix 4010/4014 graphics (design: `docs/c/tektronix.md`)

Checked against the code on 14 December 2026: each item below says what is built. For ndtermx, ndterm, the RP2350pc board and the
sintranx kernel (Ronny, 9 December 2026: ndterm too, also for sintranx). Ported from the C# RetroTerm where it has the rule, written
from the 4014 manual where it does not, checked against tek2plot, xterm and Tek4010, which are
never copied. Research in `docs/c/research/tektronix/`.

1. [ ] Ronny's decisions of section 7 of the design: 1, 3 and 4 decided, 2 waits for the C# work.
1b. [ ] Memory per program (Ronny, 9 December 2026: the board must behave differently from
        sintranx and the PC programs, as graphics needs more RAM). The library never chooses
        memory itself and has no platform #if (house C standard 12.2); each program gives it a
        memory description at start:
        - `RtMemory`: a function to get a block, one to give it back, a cap in bytes, and a
          name for the log. The Tektronix store (design section 3), and later the scrollback
          and the RtTerm itself (today one malloc in `src/c/shared/terminal/term.c`), take their room from it.
        - At the cap: the oldest steps go and a flag says so (design section 3); the picture is
          never left half-kept. A request that is refused is logged once, not per byte.
        - PC programs and sintranx: the heap, a large cap (sintranx keeps one picture per SINTRAN
          terminal, so its cap is per terminal and in its settings).
        - RP2350pc board: an area of its 8 MB PSRAM (APS6404L; size stated by Olimex, to be
          measured on the board) handed out by a small block allocator in
          `src/c/ndtermx-rp2350pc/`; main RAM stays for the screen, USB and the stacks. First a PSRAM
          bring-up: set it up, measure its size and speed, log both.
        - The board draws from the steps into its own 1-bit picture (the pixel drawer, item 5),
          not through SDL; if PSRAM is too slow for redrawing every frame, the drawn picture is
          kept and only new steps are drawn (measured first).
        - A test runs the store with the board's cap and a tiny cap on the PC, so the board's
          limits are checked without the board.
2a. [x] Decoder (`src/c/shared/terminal/tek.c`) and the TD720 board picture with its dot writers, line patterns,
        ROM line walk, scaling and painter (`src/c/shared/terminal/td720.c`), ported from the C# (commit
        075d315); `src/c/tests/test_tek.c` has the cases of its tests; builds for the RP2350pc too
        (Ronny, 10 December 2026: the board picture, not a step list, for the TDV 2200).
2. [ ] The rest of the 4010 core. Built (`src/c/shared/terminal/tek.c`, `src/c/shared/terminal/tek4014.c`, `test_tek.c`): modes,
       address bytes, omitted bytes, incremental plot, line styles, CR back to text, character
       sizes, margins, erase, and (615ff43, 22 December 2026) bypass and ESC SUB leaving graph
       mode, from the 4014 user manual Table 2-1. Not built, for later (Ronny, 22 December 2026):
       the Extra byte's two low bits, 4096 x 4096 points. The picture is 1024 x 1024 and no screen
       here shows more dots than that; worth building only with a screen of higher resolution.
3. [ ] The 4014 parts the C# lacks, from the manual: Extra byte (4096 x 4096), special point plot
       and intensity, beam modes, write-through; unit tests with the page of each rule.
4. [x] Replies: TD720 identify, ESC ENQ status, GIN with the caller's position and key; tests.
       The 4014 status byte: done 22 December 2026 (Ronny: the manual, in C and C#). 35h alpha,
       37h margin 2, 39h graph mode, test tek4014_status_byte. The C# RetroTerm still sends 68h:
       written in its docs/BUGS.md for that work.
5. [ ] Pixel drawer into `RtSurface`: built (`rt_td720_paint`, `rt_tek4014_paint`). Stored pictures
       of the corpus to compare with: not built.
6. [-] `rt_tek_encode` and the round-trip test: dropped (Ronny, 22 December 2026). The 4014 code
       keeps a dot picture, not a list of lines, and no program needs the bytes back.
7. [x] Into `RtTerm`: the TDV 2200 with its graphics board, and the 4014 as a mode of the VT100
       (CSI ? 38 h) in place of a model of its own.
8. [x] C# against C: the points of 11 streams (`src/c/tests/tek/expected-csharp.txt`, `test_tek.c`
       csharp_streams).
9. [ ] tek2plot as an automatic check through `RT_ORACLES`.
10. [x] ndtermx: the picture at any window size, the crosshair from the mouse. Painted by the
        library's pixel drawers, not by a library `rttek_sdl`. The RP2350pc board and ndterm do not
        show the 4014 picture yet (board: asked of the board session, 14 December 2026).
11. [x] NOTIS-BG bytes as test input: three streams in `src/c/tests/tek/notis-bg`.
12. [ ] Native drawing interface for new programs in this library: its own record kind in the same
        store, drawn by the same drawers, never turned into Tektronix bytes (Ronny, 5 December
        2026); sintranx maps 175B onto it.
13. [ ] ndterm (in a shell window, also as the viewer of sintranx pictures over ssh): Tektronix
        pictures shown in the shell window. How is open: a graphics protocol of the window
        program (sixel, kitty) where it has one, or drawn with characters; Ronny decides after
        the choices are listed with which terminals take each one.
14. [ ] (Built in ndtermx and on the board, commits 8964819 and 85ccdda; not in ndterm; sintranx not
        checked.) Light pen from the mouse in ndterm, ndtermx, the board and sintranx: a click on the
        picture is the pen touching there (Ronny, 5 and 9 December 2026). ndterm reads the
        mouse with the shell window's mouse reports. The report's bytes are read from the TD720
        ROM (`docs/c/tektronix.md`).
15. [x] The RP2350pc board: a USB mouse for the light pen and the crosshair, and the picture's
        steps in PSRAM if main RAM is too small (Ronny, 9 December 2026).

## Phase 9 - ndtermx on the Olimex RP2350pc (design: `docs/c/rp2350pc/README.md`)

A stand-alone terminal: HDMI monitor, USB keyboard, 3.3 V serial. Board facts with their sources
in `docs/c/rp2350pc/hardware.md`; the code read in `docs/c/rp2350pc/port-analysis.md`; video,
USB and build choices in `docs/c/rp2350pc/software-options.md`.

Decided by Ronny, 5 December 2026:
- USB follows the cable: no PC cable in USB-PGM1, the hub and the keyboard work; a PC cable in,
  the board is a USB CDC serial port and the hub is off (the board holds the hub in reset then).
  The UART on UEXT always works.
- The picture: 640 x 480 HDMI, one bit per dot, 38 KB in the chip's RAM.
- 80 columns only, no 132.
- No Bluetooth (the board has no radio).

Cleanup first (house rule), with no change in how ndterm and ndtermx behave:
1. [x] One shared list of the library and rtnet source files, used by `src/c/CMakeLists.txt` and the
       board build, so the two cannot drift apart.
2. [x] Memory from the caller where the programs allocate today, so the board can give fixed
       memory: `session_create_in` (`src/c/shared/ui/session.c`, test `session_memory`),
       `text_layer_init_in` and `screen_view_init_in` (`src/c/ndtermx`, test `pictures_in`),
       also in the packed pixel formats; `rt_render_size_of` sizes a picture without a copy.
3. [x] Split program logic from platform calls. Done for the settings: the text in a buffer in
       `src/c/shared/ui/settings.c` (`settings_parse`, `settings_write`, test `settings_text`), the
       file on disk in `src/c/shared/ui/settings_file.c`. Done for the program logic: `app.c`
       uses no files and no sockets; the settings store, --feed and MCP are behind
       `src/c/shared/ui/app_host.h`, given for the PC by `app_host_pc.c`. Done for the status bar
       and the menu box: one shared VT100 for both, drawn without SDL in
       `src/c/shared/ui/text_layer.c`; the terminal's screen picture drawn without SDL in
       `src/c/ndtermx/screen_view.c`. What stays in `src/c/ndtermx/main.c` is the PC's own:
       the SDL window and textures, the drawn keyboard, the mouse, TrueType. Keys reach the
       shared code as `KeyEvent` (`app_event`), the clock through `app_tick`; the board's own
       main.c calls the same.

Then the board:
4. [x] A 1- and 2-bit pixel format in the pixel drawer, with tests: `RT_PIXEL_MONO1`,
       `RT_PIXEL_GREY2` (`src/c/shared/terminal/include/retroterm/rt_render.h`), test `packed` in `src/c/tests/test_render.c`.
5. [ ] `src/c/ndtermx-rp2350pc`: pico-sdk build, HDMI output on the HSTX pins, USB keyboard through the
       hub, UART1 on UEXT2 and UART0 on UEXT1, USB CDC, settings in flash, the F12 menu.
       Done: the pico-sdk build (board header `src/c/ndtermx-rp2350pc/boards/olimex_rp2350pc.h`, the
       library from `src/c/cmake/sources.cmake` at 80 columns, a terminal in fixed memory, LED
       blink); runs on the board (6 December 2026). USB serial (CDC) beside UART0. HDMI:
       640 x 480 at 60 Hz from the 1-bit picture through HSTX (`src/c/ndtermx-rp2350pc/hdmi.c`),
       the terminal's text seen on a monitor, 59.87 frames a second measured on the board.
       Modes 640 x 480 and 720 x 400 (80 x 25 with a margin, edge test box). USB keyboard
       through the hub (`src/c/ndtermx-rp2350pc/usb_keyboard.c`, TinyUSB host, US layout), keys seen
       on the screen; works only with no cable in USB-PGM1 (build option RP2350PC_USB_KEYBOARD,
       USB serial when OFF). USB serial adapters as the line through the hub, beside the keyboard
       (`src/c/ndtermx-rp2350pc/usb_serial.c`; TinyUSB 0.21.0 from `tinyusb-version.txt` for its
       CDC-ACM, FTDI, CP210x, CH34x and PL2303 drivers): an FTDI 0403:6001 opens at 9600 8N1
       with DTR/RTS on the board; keys out on it, bytes in to the terminal (keys beyond plain
       text, Return, Backspace, ESC, Tab and CTRL+letter wait for app_event). Still to do: the Norwegian layout from Ronny's keyboard, UART1 as
       the main line, following the cable, settings in flash, the F12 menu.
6. [x] `make c-rp2350pc` (build folder `src/c/build-rp2350pc`) and a `build-rp2350pc` job in
       `.github/workflows/build-release.yml` that puts the `.uf2` in the release.
       Done: `make c-rp2350pc` and the job `build-rp2350pc` (the .uf2 and flashing.md go in the
       release as ndtermx-rp2350pc.zip). The job has not run on GitHub yet.
7. [ ] A picture test: a byte file in, the 1-bit picture out, compared with a stored picture.
8. [ ] By hand (Ronny): on the board, against the ND-120 on FPGA and a TTL-to-USB cable.

## Phase 9b - Board storage: the microSD card next to the USB stick

- [x] The card asked at start and every 10 s, read only (`src/c/ndtermx-rp2350pc/board_sd.c`): on the
      board a 31167 MB SD32G answers; shown on the Hardware page.
- [ ] Logs and screenshots go to the USB stick; to the microSD card when a card is in and no
      stick is (Ronny, 9 December 2026). Needs a block driver for the card in SPI mode under the
      FatFs already used for the stick (`src/c/ndtermx-rp2350pc/usb_storage.c`), and one place that
      chooses the drive. Card detect is not fitted (R96), so "a card is in" is "the card
      answers".
- [ ] Hardware page and status line say which drive files go to.

## Phase 10 - Kermit file transfer (Ronny, 9 December 2026)

Send and receive files with Kermit, mainly to and from SINTRAN. Ported from the C# RetroTerm,
which has it: `src/RetroTerm.Core.Protocols.Kermit/` in the RetroTerm repository (engine,
packets, checksums, encoding, options, statistics), its auto-detect in
`src/RetroTerm.Core/Session/TerminalSession.cs` (`KermitAutoDetectEnabled`,
`ScanForKermitSendInit`) and its settings in `src/RetroTerm.Desktop/Views/PreferencesView.axaml`.
Read again before porting: the C# is being changed. Same in all programs (rule of 9 December):
ndtermx, ndterm, the board, and the web terminal.

1. [ ] Read the C# Kermit code and write down its parts, its settings and what it lacks.
2. [ ] Kermit engine in the C library: plain C, no files, no allocation per byte; the program
       gives the file reading and writing (as `IKermitFileHandler` in the C#). Unit tests,
       and a run against C-Kermit or the C# engine as the check.
3. [ ] Settings as in RetroTerm (`KermitOptions`): packet size, timeout, retries, padding, end of
       line, quote characters, parity, 8th-bit quoting, start mark, and auto-detect download (a
       Send-Init packet from the host starts a receive by itself). Kept in the settings file
       and in the F12 menu.
4. [ ] F12 menu: Send file (pick a file), Receive file, a progress line (bytes, packets,
       retries), Cancel.
5. [ ] The board: files picked from and saved to the USB stick or the microSD card (phase 9b);
       received files go to the drive in use.
6. [ ] ndtermx and ndterm: files from and to a folder (the current one, or set in the settings).
7. [ ] By hand (Ronny): send a file to SINTRAN and get one back, on nd100x and on the board.

## The ndterm session: keys, graphics, ndtermx, options, MCP (plan of 18 December 2026)

Who owns which files: decided by Ronny on 13 December 2026 (ndterm: keys, graphics,
`src/c/ndtermx/main.c`, options, MCP; the other session: OPCOM, the board, Kermit, net, docs, CI).
Order: bugs first, then cleanup, then new work.

1. [ ] Bug, wait for the answer: CR and LF as the real TDV 2200/9 S does them with set-up
       Carriage Return = CRLF, CSI 32 h, CR or LF inside an escape sequence, local echo. The
       questions went to the TDV firmware session on 14 December 2026; each answer becomes a
       case in `src/c/tests/test_crlf.c`.
2. [ ] Bug, Ronny decides: the board's "Enter sends" is CR LF; the real RETURN key sends CR only
       (src/shared/spec/tdv2200/keys.json C13). An LF sent late can make the next line start too far right.
       Ronny tries CR with SINTRAN on the line.
3. [ ] By hand (Ronny): the keys changed on 14 December 2026 (Ctrl with RETURN, LF, DEL, HOME
       and the arrows), FUNK on the left Windows key, PC Tab, Backspace, HJELP, SLUTT, PUSH.
4. [ ] Phase 8 items not built (bypass, ESC SUB and the status byte done 22 December 2026):
       stored pictures to compare with; 1b memory per program; 3 the 4014's finer
       points and beam modes (4096 points for later); 9 tek2plot; 12 drawing for new programs; 13 pictures
       in ndterm's shell window (Ronny chooses how first).
5. [x] ESC A to ESC L (TDV, Extended Control on): the next character is drawn as ROM picture
       page x 100h + its byte (answer of the TDV firmware session, 18 December 2026). The C font
       is now made from the character ROM itself by `src/c/tools/gen-tdv-font.py` and checked byte
       for byte against it; the old table from `src/web/shared/fonts/FontTDV2200.ts` differed in 36
       pictures. 7Fh inside a drawing is a coordinate: checked, right, and tested.
6. [x] The web version: `src/web/shared/fonts/FontTDV2200.ts` is made from the ROM too (gen-tdv-font.py
       --ts), and --verify checks both tables against all 16384 ROM bytes (18 December 2026).
7. [x] On the board (19 December 2026, loaded on Ronny's word): build 20261219-043403-e821113,
       the page test played and its screenshot SHOT0014.BMP checked: 768 of 768 pictures right.
8. [x] Built-in page test and screenshot check (9ce159c): `src/c/shared/ui/page_test.c`,
       `src/c/tools/check_pages.c`; CTest makes a right and a one-dot-wrong shot. It found that a page
       cell holding a space was drawn blank; fixed in `src/c/shared/terminal/render.c`.
9. [x] The web version had no pages at all; built 19 December 2026 (pages as font numbers 8 to
       10), and src/web/tests/unit/fonts/tdv2200-pages.test.ts checks all 768 dot by dot against the ROM.
       The 9 web UI tests that failed before: fixed 21 December 2026 (a real key bug, PC F1 sent
       ESC O P; and tests of an old canvas design). All 1611 UI tests pass.

## Open outside the phases

Both work sessions in this repository work from this one plan (Ronny, 5 December 2026).

- [x] The address is written as on the command line (`ndterm --ssh user@host`, `ndterm nd100
      2323`), never as `ssh://` or `telnet://` (Ronny, 5 December 2026). The URL forms are still
      read when typed, and test_conn checks that.
- [ ] Message to the sintranx session (keymap rename to `RtKeymap` with 52 slots, colours, library
      news): written, waiting for Ronny to pass it on. It lies in a scratch folder of the session
      and may be lost on a restart of the machine.
- [ ] SSH, by hand (Ronny): a real login with `ndterm --ssh user@host` and ndtermx. The first contact
      must ask about the fingerprint, then a password or a key. No SSH server runs here.
- [ ] At the first push (other session): the BSD jobs expect OpenSSL (LibreSSL on OpenBSD) from the
      base system and have no install line for it; not checked (`.github/workflows/build-release.yml`).
- [ ] At the first push (other session): libssh2 on Windows uses the Windows crypto (WinCNG,
      `src/c/shared/net/CMakeLists.txt`) and has never been compiled.
- [ ] Ronny decides at the push: the Linux release links the system OpenSSL 3 as a shared library,
      so the target needs libssl3; or it is linked into the program, as on macOS.
- [ ] Not checked against today's code: the window title of the TypeScript console shows "VT100"
      in place of the terminal type of the settings (the web part, not `src/c/`).

## Known and not planned

- SSH Send break does nothing: libssh2 1.11.1 has no call for the break request of RFC 4335, so
  `ssh_break` in `src/c/shared/net/ssh.c` gives "not supported".
- SSH key files with a passphrase are not used (only tried with an empty passphrase); such keys
  work through the SSH agent only (`by_key_files` in `src/c/shared/net/ssh.c`). Only if Ronny wants it.

- The C# emulator moves 1 column by default for SL and SR; the ND-1200 manual says 40.
- The C# emulator keeps a saved cursor for each of the two screens; the C library keeps one.
- The C library has no TDV 2215 model.
- TDV pictures without a Unicode character: set 2 codes 38 and 45 to 4C, set 3 codes 2B, 2C,
  3C to 3F and 7C, all of set 4.
