# ndtermx on the Olimex RP2350pc - port analysis

Date: 5 December 2026. Read-only study of the C code; nothing was built or run.

Target as given by Ronny: Olimex RP2350pc, RP2350B, 520 KB SRAM, "likely" 8 MB PSRAM, pico-sdk,
no operating system, no SDL, HDMI video, USB keyboard, USB CDC and UART serial.

Rules for reading this file:

- Every fact about the code has `file:line`. Paths are from the repository root.
- "Inferred" marks a conclusion that was worked out, not read. "Unknown" marks something that
  was not found and must be checked.
- Sizes of structs are worked out by hand from the field lists (inferred). Nothing was
  compiled, so `sizeof` was not measured. The first job of the port is to print the real sizes
  (an `arm-none-eabi-size` run and a `printf("%u", sizeof(RtTerm))` on the board).
- Whether the RP2350pc really has PSRAM, and how HDMI is wired (HSTX pins), is unknown here:
  not in this repository. Both must be read from the Olimex schematic before any memory plan
  is fixed.

---

## 1. The library (`src/c/shared/terminal`, `src/c/shared/terminal/include/retroterm`)

### 1.1 What is already free of the operating system

The library target is `retroterm`, sources listed at `src/c/CMakeLists.txt:26-42` and
`src/c/CMakeLists.txt:59-68`.

`#include <...>` lines in `src/c/shared/terminal` and `src/c/shared/terminal/include/retroterm` other than `stdint.h`, `stddef.h`,
`stdbool.h`, `string.h` are only these (grep of all files):

| File | Include | Used for |
|---|---|---|
| `src/c/shared/terminal/keymap.c:12` | `stdio.h` | `snprintf` only (`src/c/shared/terminal/keymap.c:101`, `:202`, `:206`, `:223`, `:263`, `:281`, `:287`) |
| `src/c/shared/terminal/colours.c:10` | `stdio.h` | `snprintf` only (`src/c/shared/terminal/colours.c:159`) |
| `src/c/shared/terminal/term.c:9` | `stdalign.h` | `alignof` check in `rt_term_init` (`src/c/shared/terminal/term.c:325`) |
| `src/c/shared/terminal/term.c:10` | `stdlib.h` | `malloc`/`free` in `rt_term_create`/`rt_term_destroy` (`src/c/shared/terminal/term.c:342`, `:347`, `:354`) |

No file, thread, socket, clock or SDL call was found in `src/c/shared/terminal` (grep for `fopen`, `pthread`,
`time(`, `clock`, `getenv`, `malloc`, `calloc`, `free` gave only the `term.c` lines above).
The headers say the same about themselves:

- `src/c/shared/terminal/include/retroterm/rt_render.h:7` - "No operating system, no memory allocation, no clock".
  Time comes in from the caller as `now_ms` (`src/c/shared/terminal/include/retroterm/rt_render.h:142`,
  `:167`).
- `src/c/shared/terminal/include/retroterm/rt_vkeyboard.h:7` - "No drawing, no operating system, no memory
  allocation".

`snprintf` exists in the newlib that pico-sdk links (inferred: pico-sdk uses the
arm-none-eabi newlib C library). It pulls in printf code, a few KB of flash (inferred).

**Can go as-is:** every file in `src/c/shared/terminal`. The one allocation has a no-allocation twin:
`rt_term_init(void *memory, size_t size, ...)` at `src/c/shared/terminal/term.c:320` takes the caller's
memory. `rt_term_create` (`src/c/shared/terminal/term.c:340`) is only a `malloc` wrapper around it.

**Not as-is:** nothing in the library itself. The problems are in how the programs call it
(section 2) and in the pixel format of the renderer (1.3).

### 1.2 Static tables (flash, `const`)

| Table | Where | Size |
|---|---|---|
| TDV 2200 ROM font | `g_rt_font_tdv2200[1020][14]`, `src/c/shared/terminal/font_internal.h:20-23` | 14 280 bytes |
| VT100 font | `g_rt_font_vt100[128][10]`, `src/c/shared/terminal/font_internal.h:21-24` | 1 280 bytes |
| colour sets, key tables, vkeyboard runs and glyph rows | `src/c/shared/terminal/colours.c:16`, `src/c/shared/terminal/keys.c:33`, `:44`, `src/c/shared/terminal/keys_vt.c:27`, `src/c/shared/terminal/keys_tdv.c:19`, `src/c/shared/terminal/vkeyboard.c:41`, `:77`, `src/c/shared/terminal/vk_render.c:62` | small; not measured (inferred: a few KB in all, from file lengths 163-426 lines) |
| DejaVu Sans + DejaVu Sans Mono | made into C byte tables by `src/c/ndtermx/CMakeLists.txt:93-115`, from `src/c/ndtermx/fonts/` | 757 076 + 340 712 = 1 097 788 bytes (`wc -c`) |

The DejaVu tables are not part of the library; they belong to ndtermx and are only used by
SDL_ttf (`src/c/ndtermx/key_font.c:10`, `src/c/ndtermx/screen_font.c:10`). They must be left
out of the board build: there is no SDL_ttf/FreeType there, and 1.1 MB of flash for fonts that
nothing can draw is waste. The board draws with the ROM fonts only.

### 1.3 Working memory (RAM)

`RtCell` (`src/c/shared/terminal/include/retroterm/rt_term.h:69-79`): `uint32_t codepoint`, `uint16_t attrs`, three
`uint8_t`, then two `RtColor` (`uint32_t`, `src/c/shared/terminal/include/retroterm/rt_term.h:66`). Inferred size
on ARM: 4 + 2 + 3 = 9, padded to 12, + 8 = **20 bytes**.

`RT_MAX_ROWS` is 25 (`src/c/shared/terminal/include/retroterm/rt_term.h:33`). `RT_MAX_COLS` is 132 by default
(`src/c/shared/terminal/include/retroterm/rt_term.h:35`, `src/c/CMakeLists.txt:10`); it may be set to 80, and must be the
same for the library and every user of it (`src/c/shared/terminal/include/retroterm/rt_term.h:35` comment,
`src/c/CMakeLists.txt:45`).

The big arrays of `struct RtTerm` (`src/c/shared/terminal/term_internal.h:80-145`):

| Field | Line | 132 columns | 80 columns |
|---|---|---|---|
| `screens[2][25][COLS]` | `src/c/shared/terminal/term_internal.h:91` | 132 000 | 80 000 |
| `rect[25][COLS]` | `src/c/shared/terminal/term_internal.h:137` | 66 000 | 40 000 |
| rest (parser, tabs, push keys 16x48, `waiting[256]`, ...) | `:84-145` | about 2-3 KB (inferred) | about 2 KB (inferred) |
| **RtTerm, inferred** | | **about 200 KB** | **about 122 KB** |

`RtScreen` (`src/c/shared/terminal/include/retroterm/rt_screen.h:19-31`) holds one `cells[25][COLS]`:
**about 66 KB** at 132 columns, **about 40 KB** at 80 (inferred).

`RtVKeyboard` is small: `lit[128/32]` plus fields (`src/c/shared/terminal/include/retroterm/rt_vkeyboard.h:25`,
`:65`).

**Renderer pixel format.** `RtPixelFormat` has only `RT_PIXEL_ARGB32` and
`RT_PIXEL_RGBA_BYTES`, both four bytes a pixel (`src/c/shared/terminal/include/retroterm/rt_render.h:45-50`,
`:55`). A 640 x 350 picture (80 x 25 cells of 8 x 14, `src/c/shared/terminal/include/retroterm/rt_render.h:11`) is
640 * 350 * 4 = **896 000 bytes** - more than all SRAM. The board needs either:

- a new pixel format in `rt_render.h` / `src/c/shared/terminal/render.c` (8 bits a pixel, RGB332 or a palette
  index; or 1 bit a pixel plus a colour per cell), or
- drawing one cell row at a time into a small 32-bit strip and converting it into the HDMI
  frame buffer.

The first is cleaner (one place, tested by the existing picture tests). The format of the
HDMI frame buffer depends on the HSTX/DVI code chosen; unknown until that is chosen.

### 1.4 Estimate (all inferred)

Flash:

| Part | Estimate |
|---|---|
| library code (about 10 800 lines in `src/c/shared/terminal`+headers, `wc -l`) | 60-100 KB |
| fonts and tables | about 20 KB |
| rtnet `conn.c` + `telnet.c` (if kept) | 10-15 KB |
| app_common without MCP/settings files | 40-60 KB |
| pico-sdk, TinyUSB host + CDC, HDMI driver, newlib printf | 60-120 KB |
| **total** | **about 200-320 KB** of flash (the board has megabytes of flash; unknown size, likely 16 MB per Olimex) |

RAM with the present ndtermx design (section 2.4) does not fit in 520 KB SRAM. A trimmed
design with `RT_MAX_COLS=80`, one terminal, one screen copy, an 8-bit 640 x 480 frame buffer:

| Part | Estimate |
|---|---|
| one RtTerm (80 cols) | 122 KB |
| one RtScreen (80 cols) | 40 KB |
| frame buffer 640 x 480 x 1 byte | 300 KB |
| stacks, USB, serial ring buffers, menu text | 20-40 KB |
| **total** | **about 480-500 KB** - right at the 520 KB limit |

So either the frame buffer goes to PSRAM (if the board has it), or the frame buffer is made
smaller (1 bit a pixel = 38 KB, or a 640 x 350 picture = 224 KB at 8 bits), or the screen is
made from cells line by line while HDMI scans (no frame buffer at all). This choice must be made
before code is written; see section 5.

---

## 2. ndtermx

### 2.1 What it uses from SDL

Counted by grep of `SDL_`/`TTF_` names in `src/c/ndtermx/*.c`.

| Group | Calls, with example lines |
|---|---|
| start/stop | `SDL_Init`, `SDL_Quit`, `SDL_GetError` (`src/c/ndtermx/main.c:1327`) |
| window | `SDL_CreateWindow` area in `open_window` (`src/c/ndtermx/main.c:386`), `SDL_SetWindowTitle`, `SDL_SetWindowIcon` (`set_icon`, `src/c/ndtermx/main.c:138`), `SDL_WINDOW_RESIZABLE` |
| renderer and textures | `SDL_Renderer`, `SDL_CreateTexture` (`src/c/ndtermx/main.c:201-212`), `SDL_UpdateTexture`, `SDL_RenderCopy`, `SDL_RenderPresent`, `SDL_RenderSetLogicalSize`, `SDL_SetTextureScaleMode`, `SDL_SetTextureBlendMode`, `SDL_GetRendererOutputSize`; used in `present` (`src/c/ndtermx/main.c:1223`) |
| events | `SDL_WaitEventTimeout`, `SDL_PollEvent`, `SDL_KEYDOWN/UP`, `SDL_TEXTINPUT`, `SDL_MOUSE*`, `SDL_QUIT`, `SDL_StartTextInput`; dispatch in `handle` (`src/c/ndtermx/main.c:785`), loop in `run` (`src/c/ndtermx/main.c:1255`) |
| keys | `SDL_Scancode`, `SDL_Keycode`, the key table `src/c/examples/common/sdl_keys.h` (included `src/c/ndtermx/main.c:36`) |
| clock | `SDL_GetTicks` (7 uses in `src/c/ndtermx/main.c`) |
| clipboard | `SDL_SetClipboardText` (`copy_selection`, `src/c/ndtermx/main.c:547`) |
| TrueType | `TTF_*` in `src/c/ndtermx/key_font.c` and `src/c/ndtermx/screen_font.c` (`TTF_OpenFontRW`, `TTF_RenderGlyph`, `TTF_GlyphMetrics`, ...) |

### 2.2 What it uses from the C library and the OS

- `calloc` for every pixel surface: `make_surface` (`src/c/ndtermx/main.c:193-199`). The
  main screen surface is `RT_MAX_COLS * 8` by `25 * 20` pixels (`src/c/ndtermx/main.c:398`),
  that is 132 * 8 * 500 * 4 = 2 112 000 bytes at 132 columns; times `k` squared when
  enlarged (`src/c/ndtermx/main.c:975`).
- `rt_term_create` (malloc) for the status bar and menu layers (`src/c/ndtermx/main.c:227`)
  and for the session terminal (`src/c/shared/ui/session.c:43`).
- `fprintf`/`printf` to stderr/stdout in `main` (`src/c/ndtermx/main.c:1289-1329`).
- `--shot` writes a picture file (`shoot`, `src/c/ndtermx/main.c:342`).
- Command line: `options_parse(argc, argv, ...)` (`src/c/ndtermx/main.c:1287`,
  `src/c/shared/ui/options.c`).
- Threads: none found (grep for `thread` in `src/c/ndtermx/main.c` finds only the comment
  "used by its one thread", `src/c/ndtermx/main.c:85`).

Through `app_common` (`src/c/ndtermx/CMakeLists.txt:16-27`):

| File | OS use |
|---|---|
| `src/c/shared/ui/settings.c` | `fopen` read/write (`:188`, `:260`), `mkdir`/`_mkdir` (`:221-227`), `getenv` of `XDG_CONFIG_HOME`, `HOME`, `APPDATA` (`:303-305`), `sys/stat.h` (`:15`) |
| `src/c/shared/ui/app.c` | `fopen` for `--feed` (`:325`), `malloc`/`free` of the MCP server (`:356`, `:363`, `:724`), `time(NULL)` for the statistics page (`:647`) |
| `src/c/shared/ui/mcp.c` | TCP listener through `rtnet/rt_listen.h` (`src/c/shared/ui/mcp.h:37`) - sockets |
| `src/c/shared/ui/session.c` | `rt_term_create` (`:43`), `rt_conn_open`/`read`/`write`/`break`/`close` (`:77`, `:138`, `:21`, `:346`, `:98`) |
| `src/c/shared/ui/keys_in.c` | none: "No operating system" (`src/c/shared/ui/keys_in.h:8`) |
| `src/c/shared/ui/menu.c`, `json.c`, `writer.c`, `options.c` | stdio `snprintf` style only (includes at `src/c/shared/ui/menu.c:9-11`, `writer.c:9`, `options.c:9-11`); not read line by line - inferred no files |

### 2.3 Proposed split

**Shared with an RP2350 front end, as they are:**

- the whole library `src/c/shared/terminal` (section 1);
- `src/c/shared/ui/keys_in.c`, `menu.c`, `session.c` (once it takes caller memory, see 5),
  `json.c`/`writer.c` only if still used by the menu (inferred: `writer.c` is used by menu
  text; to be checked);
- `rtnet` `conn.c` and `telnet.c` (section 3).

**Must be split before it can be shared:**

- `src/c/shared/ui/app.c`: holds the settings file, `--feed`, MCP and `time()` together with
  the plain program logic. The file I/O and MCP parts should move behind small functions so the
  board build can leave them out.
- `src/c/shared/ui/settings.c`: the text format (parse and write of lines) is useful on the
  board; the file and folder code is not. Split into "settings text in a buffer" and
  "settings file on disk".
- `src/c/ndtermx/main.c`: the parts that only work on library structs - `layout_of`
  (`:462`), `button_at` (`:491`), `press_button` (`:522`), `vk_press` (`:564`), `mix`
  (`:820`), `draw_led` (`:837`), `draw_bar_line` (`:883`), `paint_bar` (`:901`),
  `paint_menu` (`:937`), `paint_question` (`:1012`), the `Layer` and the update logic in
  `update` (`:1147`) - draw into `RtSurface` with `rt_render`. They are SDL-free in what they
  do but sit in a file full of SDL. Move them into a shared `ndtermx_core.c` (name proposed)
  that knows nothing of SDL.

**New platform layer (proposed interface, one header, e.g. `src/c/ndtermx/platform.h`):**

| Need | Function (proposed) | SDL today | RP2350 |
|---|---|---|---|
| video out | `plat_present(const RtSurface *, const RtRect *dirty)` | `SDL_UpdateTexture` + `SDL_RenderCopy` + `SDL_RenderPresent` in `present` (`main.c:1223`) | copy/convert into the HSTX frame buffer |
| picture memory | `plat_surface(int w, int h)` | `make_surface` with `calloc` (`main.c:193`) | static buffer or PSRAM |
| keyboard in | `plat_poll(PlatEvent *)` giving `KeyEvent` (`src/c/shared/ui/keys_in.h`) | `handle` + `sdl_keys.h` (`main.c:785`, `:36`) | TinyUSB HID host report to `KeyEvent`; a new key table like `src/c/examples/common/sdl_keys.h` for HID usage codes |
| clock | `plat_ms(void)` | `SDL_GetTicks` | `to_ms_since_boot(get_absolute_time())` (pico-sdk) |
| wait | `plat_wait(int ms)` | `SDL_WaitEventTimeout` (`run`, `main.c:1255`) | `__wfe` / `sleep_ms` / busy loop that polls `tuh_task()` |
| settings storage | `plat_settings_load(char *, size_t)` / `plat_settings_save(const char *, size_t)` | `settings.c` files | a flash sector (pico-sdk `flash_range_erase`/`program`) |
| title/icon/clipboard | drop on board | `SDL_SetWindowTitle`, `SDL_SetWindowIcon`, `SDL_SetClipboardText` | none |
| ask the user (SSH) | `ask_user` (`main.c:1069`) already uses only the overlay layer and its own event loop | keep, built on `plat_poll` | not needed without SSH |

The `Window` struct (`src/c/ndtermx/main.c:86-134`) mixes both kinds: `SDL_Window *`,
`SDL_Renderer *`, `SDL_Texture *` fields next to `RtScreen`, `RtPainter`, `RtVKeyboard`. Split
it into a shared struct (screens, painter, look, keyboard, layers) and a platform struct
(window, renderer, textures).

The light pen / mouse paths (`mouse`, `main.c:605`), the drawn keyboard and the TrueType screen
(`screen_font.c`) are not needed on a board with a real USB keyboard; leave them out of the
first board build (inferred choice, Ronny decides).

### 2.4 Present ndtermx memory, for comparison (inferred)

`static Window w` (`src/c/ndtermx/main.c:1283`) holds three `RtScreen` (`screen`, and one in
each `Layer` `bar` and `overlay`, `main.c:76`, `:91`, `:99-100`). There are three `RtTerm`
(session, bar, overlay). At 132 columns: 3 x 200 KB + 3 x 66 KB = about 800 KB, before any
pixels. At 80 columns: about 490 KB. The bar and overlay are a full 25 x COLS VT100 each just
to draw two status rows and a menu box (`main.c:62-67` comment). On the board this must change:
the bar needs 2 rows (`BAR_ROWS`, `main.c:42`), the overlay 24 rows (`OVERLAY_ROWS`,
`main.c:43`). Options: one shared overlay terminal for both, or draw the bar text straight with
the ROM font without a terminal. Ronny decides (see section 5).

---

## 3. rtnet on the board

### 3.1 Kinds that make sense

| Kind | Board | Note |
|---|---|---|
| `RT_CONN_SERIAL` on UART | yes | pico-sdk `uart_*` |
| `RT_CONN_SERIAL` on USB CDC | yes, with care | the board is USB **host** for the keyboard. A CDC serial adapter plugged in would also be a host-side device (TinyUSB `tuh_cdc_*`). The board as a CDC **device** to a PC needs the other USB port, if the board has one; unknown, check the schematic |
| `RT_CONN_TELNET` | no | no network on the board; needs an added Ethernet or Wi-Fi part and lwIP |
| `RT_CONN_SSH` | no | needs network plus libssh2 and crypto; too large (inferred) |

### 3.2 How a pico serial line fits `rt_conn.h`

`conn.c` has no operating system code by its own description
(`src/c/shared/net/conn_internal.h:6-8`). Each kind of line gives a table of functions `RtLineOps`:
`read`, `write`, `send_break`, `handle`, `close`, `resize`
(`src/c/shared/net/conn_internal.h:17-31`). `open_line` picks the opener by kind
(`src/c/shared/net/conn.c:236-252`): `rt_tcp_open`, `rt_serial_open`, `rt_ssh_open`.

A new file `src/c/shared/net/serial_pico.c` (name proposed) gives `rt_serial_open`
(`src/c/shared/net/conn_internal.h:59`) for the board:

- `address->host` names the line: e.g. `uart0`, `uart1`, `cdc0` (proposed names; today
  `host` is a device path, `src/c/shared/net/include/rtnet/rt_conn.h:66`).
- `baud`, `data_bits`, `parity`, `stop_bits` (`rt_conn.h:68-71`) map to `uart_init` and
  `uart_set_format`.
- `read`: take from a ring buffer filled by the UART interrupt (never waits, as
  `rt_conn_read` must, `rt_conn.h:9`, `:160-166`).
- `write`: `uart_write_blocking`, or the CDC write; must not wait longer than "a few seconds"
  (`rt_conn.h:168-175`).
- `send_break`: `uart_set_break` (pico-sdk).
- `handle`: return -1 (no file descriptor, `src/c/shared/net/conn_internal.h:25-26`).
- `resize`: NULL (`src/c/shared/net/conn_internal.h:29-30`).
- `rt_line_wait` (`src/c/shared/net/conn_internal.h:69`) must also exist; it is only called from
  `ssh.c` (`src/c/shared/net/ssh.c:90`), so a simple `sleep_ms` is enough.

`rt_tcp_open` must still link: a `tcp_none.c` (proposed, like `src/c/shared/net/ssh_none.c`) that
returns `RT_CONN_E_UNSUPPORTED`, and `ssh_none.c` as it is.

Two things in rtnet allocate: `calloc` of `RtConn` in `rt_conn_open`
(`src/c/shared/net/conn.c:265`) and the line struct of each opener (`malloc` in
`src/c/shared/net/serial_posix.c:126`). pico-sdk links newlib `malloc`, so this works on the board
(inferred), but a no-allocation path would match the library rule. Low priority: one connection
at a time.

`rt_conn_parse` with the `serial:` form and `--serial` describe text
(`src/c/shared/net/conn.c:149-225`) works on any text, so it can stay.

---

## 4. Build

### 4.1 Why not reuse `src/c/CMakeLists.txt` as a subfolder

`src/c/CMakeLists.txt` always adds `net` and `apps` (`src/c/CMakeLists.txt:82-83`). `apps` reads
`package.json` and runs `git` (`src/c/ndtermx/CMakeLists.txt:4-12`), builds `ndterm` with POSIX or
Windows tty code (`src/c/ndtermx/CMakeLists.txt:34-39`), and looks for SDL2. `net` picks POSIX or
Windows line files (`src/c/shared/net/CMakeLists.txt:7-21`). None of that is right for the board. So the
board project cannot just `add_subdirectory(c)`.

### 4.2 Proposed layout

```
src/c/ndtermx-rp2350pc/
  CMakeLists.txt          pico project: include(pico_sdk_import.cmake), project(), pico_sdk_init()
  pico_sdk_import.cmake   copied from pico-sdk/external/ (finds PICO_SDK_PATH)
  board/                  Olimex RP2350pc board header if pico-sdk has none (unknown)
  main.c                  the board front end (platform layer of section 2.3)
  hdmi.c / usb_kbd.c      HSTX video and TinyUSB HID host
  tusb_config.h           TinyUSB settings (host, HID, CDC)
```

Library sources reused by path, not copied. To keep one source list (house rule: shared code in
one place), first move the list at `src/c/CMakeLists.txt:26-42` and `:59-68` into one file, e.g.
`src/c/cmake/retroterm_sources.cmake` setting `RT_LIB_SOURCES`, and `include()` it from both
`src/c/CMakeLists.txt` and `src/c/ndtermx-rp2350pc/CMakeLists.txt`. Same for rtnet's portable files
(`conn.c`, `telnet.c`, `ssh_none.c`) and the portable part of `app_common`. Without this step
the board list and the host list will drift apart.

Settings for the board build: `RT_MAX_COLS=80` (the cache value exists,
`src/c/CMakeLists.txt:10`), `PICO_PLATFORM=rp2350-arm-s`, `PICO_BOARD=` the Olimex board (unknown
name; a board header under `board/` with `PICO_BOARD_HEADER_DIRS` if pico-sdk has none). The
warning set `rt_warnings` (`src/c/CMakeLists.txt:14-24`) should be repeated by including the same
cmake file (proposed: move it into `src/c/cmake/` too).

The host build is not touched: nothing in `src/c/CMakeLists.txt` adds that folder.

### 4.3 Makefile targets

Existing style (`Makefile:7-11`, `Makefile:51-73`): a folder variable `C_BUILD_*`, a target
`c-*` that runs `$(CMAKE) -S ... -B ...` then `$(CMAKE) --build ... -- -j$(C_JOBS)`, and
`c-clean` that removes the folders.

Proposed:

```make
C_BUILD_RP2350PC = src/c/build-rp2350pc

# ndtermx for the Olimex RP2350pc: src/c/build-rp2350pc/ndtermx_rp2350pc.uf2. Needs PICO_SDK_PATH
# and arm-none-eabi-gcc.
c-rp2350pc:
	@test -n "$(PICO_SDK_PATH)" || { echo "Set PICO_SDK_PATH to the pico-sdk folder"; exit 1; }
	$(CMAKE) -S src/c/ndtermx-rp2350pc -B $(C_BUILD_RP2350PC) -DCMAKE_BUILD_TYPE=Release
	$(CMAKE) --build $(C_BUILD_RP2350PC) -- -j$(C_JOBS)
```

Plus: add `c-rp2350pc` to `.PHONY` (`Makefile:2`), add `$(C_BUILD_RP2350PC)` to `c-clean`
(`Makefile:71-72`; its comment "Removes only the three build folders" must then say four), and
a line in `help` (`Makefile:85-`). `all` and `release` stay as they are, so a plain `make` does
not need the pico tools.

### 4.4 GitHub Actions

The release workflow is `.github/workflows/build-release.yml`. Jobs: `build-linux` (`:32`),
`build-windows` (`:76`), `build-macos` (`:141`), `build-bsd` (`:181`), `release` (`:229`).
`release` runs only on a `v*` tag (`:233`), downloads every artifact into `dist/NAME/`
(`:237-239`, comment `:241-242`), zips the Linux and Windows folders (`:243-249`), and publishes
`dist/*.zip` and `dist/ndterm-macos-arm64/*.tar.gz` (`:251-256`).

New job, placed after `build-bsd` (before `release:` at `:229`):

```yaml
  build-rp2350pc:
    name: Build rp2350pc
    runs-on: ubuntu-22.04
    steps:
      - uses: actions/checkout@v4
      - uses: actions/checkout@v4
        with:
          repository: raspberrypi/pico-sdk
          ref: 2.1.1            # pin a release; RP2350 needs 2.0.0 or newer
          path: pico-sdk
          submodules: recursive # TinyUSB
      - name: Install the ARM compiler
        run: |
          sudo apt-get update -q
          sudo apt-get install -y --no-install-recommends cmake gcc-arm-none-eabi libnewlib-arm-none-eabi
      - name: Build
        env:
          PICO_SDK_PATH: ${{ github.workspace }}/pico-sdk
        run: |
          cmake -S src/c/ndtermx-rp2350pc -B src/c/build-rp2350pc -DCMAKE_BUILD_TYPE=Release
          cmake --build src/c/build-rp2350pc -j4
      - name: Stage
        run: |
          mkdir -p dist/ndterm-rp2350pc
          cp src/c/build-rp2350pc/ndtermx_rp2350pc.uf2 dist/ndterm-rp2350pc/
      - uses: actions/upload-artifact@v4
        with:
          name: ndterm-rp2350pc
          path: dist/ndterm-rp2350pc/
          if-no-files-found: error
```

Where it plugs into `release`:

1. `needs:` at `.github/workflows/build-release.yml:231` becomes
   `[build-linux, build-windows, build-macos, build-bsd, build-rp2350pc]`.
2. `files:` at `:253-255` gets one more line: `dist/ndterm-rp2350pc/*.uf2`. The `.uf2` is
   published as it is, not zipped (the zip loop at `:247` stays as it is).

The pico-sdk version `2.1.1` and the Ubuntu `gcc-arm-none-eabi` being new enough for the
RP2350 (Cortex-M33) are not checked here (unknown). The checkout step `submodules: recursive`
of the existing jobs (`:44`) is not needed in this job: no SDL_ttf, no libssh2. No tests run on
the board build; the library tests stay in the host jobs.

---

## 5. Risks, and what must be fixed first

House order: bugs, then cleanup so the code is correct, then the feature.

### 5.1 Bugs

No bug that blocks the port was found in this read. (This read did not test behaviour; it
looked at structure and OS use only.)

### 5.2 Cleanup needed before the port (wrong structure for a second front end)

1. **One source list.** The library list lives only in `src/c/CMakeLists.txt:26-42`, `:59-68`;
   rtnet's in `src/c/shared/net/CMakeLists.txt:3-21`. A second build must not copy them. Move them into
   one included cmake file (4.2).
2. **Caller memory for terminals.** `session.c` makes its terminal with `rt_term_create`
   (`src/c/shared/ui/session.c:43`), ndtermx its layers too (`src/c/ndtermx/main.c:227`).
   Use `rt_term_init` (`src/c/shared/terminal/term.c:320`) with memory the program gives, so the board can
   place it (SRAM or PSRAM) and nothing calls `malloc`.
3. **`app.c` mixes plain logic with files, MCP and `time()`** (`src/c/shared/ui/app.c:325`,
   `:356`, `:647`). Split so the board build leaves out `--feed`, MCP and `rt_listen`
   (`src/c/shared/ui/mcp.h:37`) without `#ifdef` all through the file.
4. **`settings.c` mixes the line format with the file system** (`src/c/shared/ui/settings.c:188`,
   `:221-227`, `:260`, `:303-305`). Split into text-in-a-buffer and file-on-disk.
5. **`ndtermx/main.c` mixes SDL with SDL-free drawing logic** (2.3). Split into a shared core
   and an SDL front end. This also helps the host build (smaller files).
6. **`app_common` links `rtnet` with TCP/serial for the host always**
   (`src/c/ndtermx/CMakeLists.txt:28`). Fine on the host; the board build needs its own set of
   rtnet files (`conn.c`, `telnet.c`, `serial_pico.c`, `tcp_none.c`, `ssh_none.c`).

### 5.3 Features the library needs for the board

1. **A small pixel format in the renderer** (1.3). `rt_render` only writes 4-byte pixels
   (`src/c/shared/terminal/include/retroterm/rt_render.h:45-50`). Add an 8-bit (RGB332 or palette) format, with a
   picture test like the existing ones.
2. **Memory plan.** With 132 columns and the present three-terminal design, ndtermx needs
   about 800 KB before pixels (2.4) - it does not fit 520 KB. With `RT_MAX_COLS=80`, one
   terminal, one screen copy and an 8-bit frame buffer it is about 480-500 KB (1.4) - too
   tight without PSRAM. Ronny decides between: frame buffer in PSRAM; 1-bit frame buffer;
   drawing lines while HDMI scans (no frame buffer).
3. **132-column VT100 on HDMI.** 132 x 8 = 1056 pixels wide does not fit 640 x 480 at scale 1
   (inferred). Either keep `RT_MAX_COLS=80` on the board (loses VT100 132-column mode), or a
   narrower font for 132 columns. Ronny decides.
4. **`RT_MAX_COLS` must be one value for the whole board program**
   (`src/c/shared/terminal/include/retroterm/rt_term.h:35` comment). The port CMake must set it once as a public
   define, as `src/c/CMakeLists.txt:45` does.

### 5.4 Risks (inferred or unknown)

- PSRAM on the RP2350pc: unknown. The memory plan depends on it.
- HDMI on the RP2350pc: the HSTX pins and whether a DVI driver for pico-sdk is used (for
  example the pico-sdk `hstx` examples, or PicoDVI-style code): unknown. CPU time for HDMI on
  one core plus the terminal on the other is inferred to be fine, not measured.
- USB: the RP2350 has one USB controller (inferred from RP2350 datasheet knowledge, not from
  this repository). If it is USB host for the keyboard, USB CDC to a PC on the same port is not
  possible at the same time; a hub on the host side gives keyboard + CDC adapter. PIO-USB as a
  second port is possible (inferred). Check the board.
- Flash wear: writing settings to flash on every menu change (`src/c/shared/ui/app.c:51-56`
  saves when a setting changes) - limit writes on the board.
- `snprintf`/newlib adds flash and some stack; check stack sizes (pico-sdk default 2 KB on
  core 0 is small for `char error[APP_PATH_MAX + 64u]` in `main`,
  `src/c/ndtermx/main.c:1285`, and for `uint8_t buf[4096]` in `feed_file`,
  `src/c/shared/ui/app.c:323`, which is left out anyway). Set `PICO_STACK_SIZE` larger.

### 5.5 Proposed order of work

1. (cleanup) one cmake source list for library, rtnet and app_common (5.2.1).
2. (cleanup) `rt_term_init` with caller memory in `session.c` and ndtermx (5.2.2).
3. (cleanup) split `app.c`, `settings.c`, `ndtermx/main.c` (5.2.3-5.2.5). Host ndtermx must
   look and work the same after this; the existing tests (`src/c/ndtermx/CMakeLists.txt:123-158`,
   `shot` test) check it.
4. (feature) 8-bit pixel format in `rt_render` with a picture test (5.3.1).
5. (feature) `src/c/ndtermx-rp2350pc`: HDMI test picture, then USB keyboard, then UART serial line
   `serial_pico.c`, then settings in flash.
6. (feature) Makefile target `c-rp2350pc` and the workflow job (4.3, 4.4).
