# Drawing the C terminal and its keyboard for many clients

Built: sections 2.1 (`rt_term_copy`, `rt_screen_text`), 2.2, the fonts of 3, the drawing of 5 and the SDL programs of
4.2. Where the analysis below and the headers differ, the headers are right. Not built:
the clients 4.1, 4.4 and 4.5. Read on 2026-12-02: the terminal library at 0a6049a, the
keyboard files (`rt_keys.h`, `rt_vkeyboard.h`, `vkeyboard.c`) as they lay uncommitted beside it,
sintranx at 592fd87, nd-lang's VS Code extension at 5fbace6f. Line numbers are of those states.
"Inference" marks what was not measured. Paths without a repository name are in this one.

**Recommendation.** One small C renderer in this library that turns a copied screen into pixels
in the caller's memory, and one that draws the keyboard the same way. Clients add only glue:
show the pixels, give bytes, keys and the time. The same C, compiled to WebAssembly, is the
VS Code client.

**Cost** (inference, from the code read): font tables by a generator, a screen copy of about 150
lines, the renderer about 500, the keyboard drawing about 300, each SDL program 250 to 350, the
WASM layer 200 of C and 300 of JavaScript. Pixels are 32 bits only. No smooth scroll and no
fractional scaling inside the library.

## 1. What must change in the code being written now

Terminal files:

1. **Row versions in place of one dirty flag.** `rt_term_row_is_dirty` and `rt_term_clear_dirty`
   (`rt_term.h`) serve one reader. A window, an MCP screen reader and a second view are three; each
   clears the flag for the others. Keep one `uint32_t` counter in the terminal and one per row:
   `rt_touch` sets the row's to ++counter; reset must not set them back. Also count: cursor moves,
   cursor visibility and style, lamps, and `set_video` (`tdv2200.c:88`, touches no row today).
2. **`rt_term_copy`** (section 2.1): one call that copies what changed. Today the row pointer is valid
   only until the next feed (`rt_term.h:184`), which a UI thread cannot use without holding the lock
   while it draws.
3. **Memory from the caller, beside `create`:** `rt_term_size()` and `rt_term_init(memory, ...)`.
   `sizeof(RtTerm)` is 202,912 bytes (measured on x86-64; a cell is 20), nearly all of it two screens
   and a rectangle buffer of 25 x 132 (`term_internal.h:90`, `:134`). WASM then needs no allocator. A
   small machine needs `RT_MAX_COLS` as a build setting (a TDV is always 80 columns).
4. **No `stdio.h` in the library.** `snprintf` is used 7 times: 6 in `term.c` for the names of
   unhandled sequences, 1 for the cursor report (`vt100.c:543`). Else the code calls only memcpy, memmove, memset, strcmp, strlen,
   strchr, calloc and free (counted).
5. **`rt_term_model(term)`:** a renderer needs it to choose the font.
6. **National glyphs: one truth.** `rt_cell_unicode` (`term.c`, citing 2215 9.1.2 to 9.1.4) gives
   Swedish 5E as `^` and 7E as a broken bar; `FontTDV2200.ts` draws U-umlaut and u-umlaut there, has
   the paragraph sign at German 40 (the C does not), and leaves Norwegian 7E a tilde (the C: broken
   bar). Copied text and picture would differ. The terminal's author checks 2215 9.1 again, and the
   glyph table follows `rt_cell_unicode`, so the two cannot part.
7. **`rt_cell_unicode` gives 0 for fonts 2 to 4 and the NDSS sets.** Such text cannot be copied or
   read by MCP. Not blocking: the copy gives U+FFFD until a table exists.
8. **Answers off.** `callbacks.send == NULL` keeps the terminal silent today: promise it in the
   header. sintranx needs it (4.1, the ssh line).

Keyboard files:

9. **Lamp places.** The terminal has lamps EXP, APP, BUSY, MSG (`rt_term_lamp`); the keyboard has no
   place for them. Add `rt_vkeyboard_lamp(int lamp, int *x, int *y, const char **label)`. TS draws
   lamps CLR, SET, BLK at y = -15, outside its own view box (`VirtualKeyboard.ts:283`, `:350`): not a
   model to copy.
10. **The compact keyboard is not smaller.** It keeps F54 (right edge 1569) and A47 (bottom 445) at
    their old places, so `rt_vkeyboard_size` gives the full size (read from `s_runs`). Lay the compact
    keys out again or drop "compact".
11. **Press result.** For PUSH and LOCAL the caller must have saved the modifiers before the call
    (comment of `rt_vkeyboard_press`). Return them: `RtVPress {int bytes; RtKeyLocal local; int push;
    unsigned mods;}`. The same for `rt_keys_tdv_host` with ALT, where the caller does not see which
    TDV key was meant.
12. **A held key.** `rt_vkeyboard_is_on` knows only SHIFT, CTRL, CAPS and LOCK. Add `int held` (key
    index + 1; 0 none) to `RtVKeyboard`, set by the client, so that a drawing shows the pressed key.
13. **No VT100 form.** `rt_vkeyboard_press` always gives TDV codes. Say in the header that a VT100
    window must not offer this keyboard until it has a table of its own.

Both: keep what the headers promise now (no changing static state, no OS); fixed-width types in what
a WASM client calls. Nothing else needs redoing.

## 2. Layers

```
host bytes -> RtTerm (exists) -> RtScreen (copied cells) -> rt_render -> caller's pixels -> host shows
host keys  -> rt_keys / rt_vkeyboard -> bytes -> host       rt_vkdraw -> caller's pixels
```

### 2.1 Screen copy: `rt_screen.h`

```c
typedef struct
{
    uint32_t version;                 /* 0: nothing copied yet */
    uint32_t row_version[RT_MAX_ROWS];
    RtModel model;
    int rows, cols;
    RtState state;                    /* cursor, reverse screen, video */
    RtLampState lamps[RT_LAMPS];
    RtLineSize sizes[RT_MAX_ROWS];
    RtCell cells[RT_MAX_ROWS][RT_MAX_COLS];
} RtScreen;

/* Copy the rows whose version differs. true when anything changed. Zero the RtScreen before its
   first use and when it is given another terminal. */
bool rt_term_copy(const RtTerm *term, RtScreen *screen);

typedef struct { int row0, col0, row1, col1; bool block; bool on; } RtSelection;

/* UTF-8, rows joined with LF, trailing blanks cut. Returns the bytes needed, as snprintf does. */
size_t rt_screen_text(const RtScreen *s, const RtSelection *sel, char *out, size_t cap);
```

The caller owns the RtScreen (66 KB of cells, 40 KB of them used at 80 x 25). **Lock:** the library has
none. A host with a feeding thread holds its own lock around `rt_term_feed` and `rt_term_copy`, and
draws from the copy without it. Callbacks run inside the feed (`rt_term.h`, file comment), so with the
lock held: `send` may append to a queue under that same lock and may not take it again. A selection is
the client's; it is cleared when a row in it changes.

### 2.2 Pixel renderer: `rt_render.h`

```c
typedef enum { RT_PIXEL_ARGB32, RT_PIXEL_RGBA_BYTES } RtPixelFormat;
/* ARGB32: a native uint32_t 0xAARRGGBB (SDL ARGB8888). RGBA_BYTES: bytes R G B A (canvas, PNG). */

typedef struct { void *pixels; int width, height; size_t stride; RtPixelFormat format; } RtSurface;
typedef struct { int x, y, w, h; } RtRect;

typedef struct
{
    uint32_t foreground, background, cursor, selection; /* 0xAARRGGBB; background A 0: leave clear */
    uint32_t palette[16];
    int scale_x, scale_y;                               /* 1 to 8 */
    bool cursor_blinks_always;
} RtLook;

typedef struct                        /* caller's memory; zero it to force a full repaint */
{
    uint32_t row_version[RT_MAX_ROWS];
    RtSurface last;
    RtLook look;
    RtSelection selection;
    int rows, cols, cursor_row, cursor_col;
    bool blink_on, cursor_on, reverse, video;
    uint32_t missing;                 /* characters with no glyph, drawn as a hollow box */
} RtPainter;

void rt_render_size(const RtScreen *s, const RtLook *look, int *width, int *height);

/* Draw what changed. Rectangles drawn go to rects; returns their number, 0 for none, -1 when the
   surface is too small. max_rects RT_MAX_ROWS is always enough. */
int rt_render_paint(RtPainter *p, const RtScreen *s, const RtLook *look,
                    const RtSurface *surface, const RtPaint *paint);

/* Milliseconds until something on the screen blinks; UINT32_MAX when nothing does. */
uint32_t rt_render_next(const RtScreen *s, const RtLook *look, uint32_t now_ms);

/* The character position at a pixel, wide lines counted; false outside. */
bool rt_render_cell_at(const RtScreen *s, const RtLook *look, int x, int y, int *row, int *col);
```

No allocation, no OS, no clock, no state but the caller's. One painter per surface, used by one thread.

| Subject | Rule |
|---|---|
| Blink, cursor | as the C#: the cursor half a second on and half off, text one second on and one off. Only rows with blinking cells and the cursor's row are repainted. Only the blinking cursor styles blink; there is no option to blink every cursor, as TS and sintranx do |
| Cursor shape | as the C#: filled with the cursor's colour over the character; underline 2 pixels at the bottom; bar 2 pixels astride the left edge of the cell. On a screen that is inverse as a whole the C# cursor has the colour of the ground and cannot be seen; so it is here, with the default look. TS lays half-transparent colour over the cell (`CanvasRenderer.ts:450`) |
| Attributes | as the C#: bold: 40 percent brighter, and the glyph again one pixel to the right, which may reach into the next cell; dim: half the colour; underline in the last but one row, not under a space; hidden: no glyph; reverse and DECSCNM exchange colours and cancel each other; protected, italic and strike are not drawn |
| Video off | the whole surface is background, without a cursor (2215 8.4). The C# drawing does not look at the switch |
| Line sizes | by row (`RtLineSize`); wide: 2 x across, the first cols/2 cells (39 positions on a TDV, `rt_last_col`); tall: top or bottom half. TS holds these per cell; the C model is the one to keep |
| 80 x 25, 80 x 24, 132 | cells: TDV 8 x 14 of 16 stored rows (`FontTDV2200.ts:1061`), VT100 8 x 10 (`FontVT100.ts:150`). 640 x 350; 640 x 240, or 640 x 480 with scale_y twice scale_x; 1056 wide at 132 columns. That a VT100 pixel is twice as tall is inference, from the 16 x 20 table the font was "undoubled" from (`FontVT100.ts:10`) |
| Resize | the surface is the host's; a DECCOLM change alters `rt_render_size` and the host makes a new surface. A window never changes the terminal's own size |
| Scale | whole numbers in the library. The caller may scale the finished picture: nearest at whole factors, filtered between |
| Gaps, scan lines | no gap between cells. Scan lines (TS `FontBase.ts` stretchY) are not in the first version |
| Smooth scroll | the mode is known (`RtState.smooth_scroll`); lines jump. Moving them would need a scroll event from the terminal: not proposed |
| Bell | callback; sound, flash or nothing is the host's |
| Lamps, message line | lamps are in RtScreen and drawn with the keyboard. A privacy message is ordinary cells in the last row (`tdv_message.c`). Row 25 is a normal row |
| Scrollback | `line_off` gives each line rolled off; keeping it is the host's. Not in the first version |

### 2.3 Rejected

- **Each host draws cells itself** with its toolkit's text: no ROM glyphs, attributes written again in
  every client, no shared pixel test.
- **The renderer reads RtTerm under the lock:** a window's drawing would stop the program.
- **A callback for each changed cell:** it runs on the feeding thread, and every host builds a queue.
- **Fractional scaling in the renderer:** uneven letter stems; TS had to undo it (`CanvasRenderer.ts:525`).
- **Sharing sintranx `src/draw/raster.c`:** GPL-2.0, this library is MIT; no stride; its text is 8 x 8
  and sets pixels only (`raster.h:43`, `:78`), where cells need backgrounds and double sizes. What could
  be shared is a rectangle and a line.
- **8-bit indexed pixels:** a VT100 cell may hold a 24-bit colour, which 256 entries cannot. Add it when
  a client needs it.
- **SDL or OpenGL inside the library:** shuts out plain buffers, WASM and small machines.

## 3. Fonts

- `tools/gen-fonts.mjs` reads the TypeScript tables and writes `shared/terminal/font_tdv2200.c` and `font_vt100.c`, as
  `gen-keys.mjs` does for keys. The library supplies them; a client may pass others. One byte a row:
  1018 x 14 = 14,252 and 128 x 10 = 1,280 bytes.
- **Sets in the TDV2200 ROM:** 0-127 main with national letters at 0-31, from 128 Greek and mathematics,
  from 256 sub- and superscripts, from 384 control pictures (`FontTDV2200.ts`, file comment and `:1066`).
  Measured: 1018 glyphs, rows 15 and 16 never used, 270 glyphs are one filler pattern (51 of them in
  384-511, 24 in 512-639, 190 above). A filler is drawn as it is in the ROM. Which glyphs the NDSS sets 1-9 use
  is not known here: TS leads its set types to fonts 0, 2, 3 and 4 only (`tdv2200.c:12`).
- **Two faults in the TypeScript, not to be copied.** (1) Glyphs 8 and 28 are the same bitmap, a small
  o-umlaut, so Swedish and German capital O-umlaut are drawn small. The C# RetroTerm says the ROM has
  none and draws its own (`OUmlautUpperGlyph`): use that. (2) `UNICODE_TO_VT100_ROM`
  (`BitmapFontRenderer.ts:28`) sends U+23BA to 0F, which is the cross, and is wrong for the next scan
  lines too; the ROM has the five lines at 10 to 14. The inverse of `k_line_drawing` (`vt100.c:12`) is
  right: entry i is ROM position i.
- Glyphs 512 and 513 (paragraph sign, sharp s) were made by hand in TS; the C# and TS tables differ in
  exactly those two of 1018 (compared). Keyboard labels use 36 characters beyond ASCII (counted in
  `keys_labels.c`); those not in ROM 0-31 (Icelandic letters, guillemets, arrows) need small drawn glyphs.
- A character from UTF-8 above 7F is mapped when the ROM holds it; otherwise a hollow box, counted.
- **Sharp when scaled:** the bitmap is drawn at whole multiples; between them the host scales. SDL 3.4
  has `SDL_SCALEMODE_PIXELART` for that (sintranx's SDL is 3.4.22, `SDL_surface.h:92`). That every SDL
  driver supports it is not verified: fall back to nearest.
- **Licence and origin.** This repository is MIT; its font files name no licence. `FontVT100.ts:10`:
  "RetroCore FontVT100 character generator ROM data". `FontTDV2200.ts` is a port of the C# RetroTerm
  font, which speaks of a ROM dump and is marked MIT, Ronny Hansen. No note found says who read the
  ROMs or what the makers' rights are. The README's docs/fonts/README.md does not exist. Not a legal
  finding. A GPL program may use MIT code.

## 4. Clients

### 4.1 sintranx

Today: `SxConsole` holds plain characters, **already 80 x 25** (`app/console.h:28`; its PLAN.md still says
80 x 24), one lock, drawn with SDL's 8 x 8 debug font by `draw_terminal` (`app/main.c:318`) in a 640 x 200
box at scale 2.

| Place | Change |
|---|---|
| `app/console.c` | grid, column and row become an `RtTerm`. `sx_console_write` drops bit 7 as now (`:114`), then feeds. Its callers stay: a program's bytes (MON 1B/2B) come one a call through `run/run.c:87`, the shell's through `shell/shell.c` |
| answers | `send` appends to the key ring with the lock held (not through `sx_console_put_key`, which takes the lock). All bytes of an answer or none |
| keys | `sx_console_put_bytes` for a function key, all bytes or none: one `put_key` at a time can cut a sequence when the ring is full. For the shell cursor keys stay `SX_KEY_` codes; while a program runs (`bytes_only`) `rt_keys_tdv_host` makes bytes. The console chooses, under its lock |
| `sx_console_create` | takes a model. Also called by the editor, the file browser and ssh lines (`apps/editor.c:644`, `apps/files.c:191`, `net/line.c:257`) |
| ssh line | the client is the terminal: it gets the raw bytes (`net/line.c:60`) and answers itself. Its console must have `send` NULL, or a program gets two answers |
| reading | `sx_console_read_grid` keeps its meaning (the codes received); new `sx_console_copy(c, RtScreen *)` |
| MCP | `terminal_readscreen` gives `rt_screen_text`: national letters as UTF-8, 24 or 25 rows; the buffer (`mcp/mcp.c:208`) grows to 4 bytes a cell. `terminal_send` gets TDV keys by `rt_keys_find_name` |
| terminal type | a new window sets 93 for its session on the kernel thread, as `net/line.c:226` does for ssh lines (6, VT100); ndmonlib's own default is 6. A later SET-TERMINAL-TYPE tells SINTRAN only and does not change the window, as on a real terminal (inference) |
| `app/main.c` | `Terminal` gets an RtScreen, a painter and a texture. `draw_terminal`: copy, paint, `SDL_UpdateTexture` of the rectangles, `SDL_RenderTexture` into the content rectangle. The base size becomes 640 x 350 (VT100 640 x 480): 1280 x 700 at scale 2. The task manager shares `TERM_BASE_W/H` and `SX_CONSOLE_ROWS` and needs its own |
| threads | the texture is made and freed on the UI thread (SDL 3: UpdateTexture on the main thread only). `terminal_reap` runs on the reaper thread: free the texture in `terminal_end`. On RENDER_DEVICE_RESET make it again |
| scaling | the window keeps its rule, content = base x scale (`desktop/wm.h:20`). Nearest at whole factors, PIXELART between. 132 columns: the 1056 wide picture goes into the same window |
| Tektronix plan | its plane lies under the text (`plan-tektronix.md`): a look with background A 0 and a blended texture |

The wrap switch: a TDV's default is STOP at the last column (`rt_term.h`, `RtSwitches.end_wrap`), while the
console wraps today (`console.c:134`) and `sx_console_column` reports 80 after a full line. Question 1.

### 4.2 Clean SDL3 and SDL2 programs

Files: `src/c/examples/sdl3/main.c`, `src/c/examples/sdl2/main.c` and what they share, `src/c/examples/common`: a command on
a pseudo terminal, keys, mouse, selection and the keyboard. One thread, no lock; they wait for events 10 ms at
most. `examples/CMakeLists.txt` builds each where its SDL is found (`-DSDL3_DIR=...`); SDL2 2.0.20 is installed
on the development machine and its CMake finds 2.28.5, SDL3 is there only as built for sintranx. `ctest` runs
them with SDL's dummy driver, reads the window back and compares it with `rt_dump`. Keys and mouse have not been
tried in a window. What differs (headers of both, and SDL3's README-migration.md by line):

| | SDL2 | SDL3 |
|---|---|---|
| upload | `int SDL_UpdateTexture` | `bool SDL_UpdateTexture`, main thread only |
| draw | `SDL_RenderCopy` | `SDL_RenderTexture` (1408), SDL_FRect |
| scaling | `SDL_ScaleModeNearest`, `Linear`, `Best` | `SDL_SCALEMODE_NEAREST`, `LINEAR`, `PIXELART`; default linear (839) |
| key event | `ev.key.keysym.sym`, `.mod` | `ev.key.key`, `ev.key.mod` (387) |
| text input | `SDL_StartTextInput(void)`; text is an array in the event | per window, must be started (1014, 1016); copy the text to keep it (375) |

A key that gave bytes by KEY_DOWN must drop the text event that may follow (ALT and a letter).

### 4.3 Only a pixel buffer

`src/c/tools/rt_dump.c`: a file of bytes, one paint, a PPM of the screen and one of the keyboard. `check-picture.mjs`
compares it with the TypeScript renderer. A framebuffer program is the same with its own show. LOKI (the former NDModulE) showed no
screen driver in a search of its C files (the hits were in FreeRTOS); if it gets a screen, item 3 of section 1
decides: 203 KB a terminal as built now.

### 4.4 Web page and nd100x

nd100x's web front end uses the TypeScript RetroTerm (`template-glass/lib/retroterm`; this repository is its
submodule). A search of nd100x and nd500x found no SDL front end. Leave the page on TypeScript
until the WASM client has been used; then the same module runs in its canvas.

### 4.5 VS Code (WASM)

| | Pseudoterminal | Webview panel or view | Custom editor |
|---|---|---|---|
| gives | strings written to VS Code's own terminal and strings back (`@types/vscode` 1.82 `index.d.ts:11133` `onDidWrite: Event<string>`, `:11248` `handleInput?(data: string)`) | a page of ours: canvas, keys, pointer | a webview tied to a file |
| ROM font, TDV attributes, double size | no: font and drawing are VS Code's | yes | yes |
| 80 x 25 | only when the panel is larger: an override takes effect "when they are lower than the actual dimensions" (above `:11161`) | yes | yes |
| on-screen keyboard | no | yes | yes |
| fits | plain text programs, as now | the TDV | a session is not a file |

**A webview panel** (a tab; a view in the bottom panel later). VS Code's guide says to use webviews only when
necessary; nothing else can show this. Rejected: a Pseudoterminal with the C core turning TDV into xterm
sequences (no font, no keyboard).

**Build.** Emscripten 4.0.8 is in WSL and already builds npl (nd-lang `vscode-npl/scripts/build-wasm.sh`).
Measured, terminal and keyboard as they stand, `-O2 -sSTANDALONE_WASM --no-entry`: **53,901 bytes, 24,203
gzipped, no imports at all**, memory fixed at 258 pages (16.9 MB, the default). With fonts and renderers
about 100 KB (inference). Plain clang for wasm32 also works (Emscripten's clang 21 compiled `vkeyboard.c`
with `-nostdlib`; the system's clang 14 lists wasm32 too), but eight of the files stop at `string.h` or
`stdio.h`: no C library comes with it. With item 4 and five memory functions it would do. Recommendation:
Emscripten; it is used already and needs no headers of ours.

**Memory.** One terminal per module instance, all static: `rt_term_init` into a static block, RtScreen,
painter, pixel buffers (132 columns: 1056 x 480 x 4 = 2.0 MB; keyboard 1579 x 455 x 4 = 2.9 MB at most).
`-sALLOW_MEMORY_GROWTH=0` and 8 MB: the JavaScript view of the pixels stays valid (growth would detach it).
The core allocates only in `rt_term_create` (`rt_term.h`, file comment); with item 3 it never does.

```c
/* c/wasm/rt_wasm.c: every function is for the one terminal of the instance */
void     rtw_start(int model, int language);
uint8_t *rtw_in(void);                 /* room for RTW_IN bytes from the host program */
void     rtw_feed(uint32_t length);
uint32_t rtw_paint(uint32_t now_ms);   /* number of rectangles in rtw_rects() */
int32_t *rtw_rects(void);
uint8_t *rtw_pixels(void);             /* RGBA bytes, rtw_width() x rtw_height() */
uint32_t rtw_next(uint32_t now_ms);
int      rtw_key(int host, uint32_t mods);      /* bytes added to the answer buffer, or RT_KEYS_E_ */
int      rtw_char(uint32_t codepoint, uint32_t mods);
int      rtw_vk_down(int x, int y, uint32_t mods);
void     rtw_vk_up(void);
uint32_t rtw_vk_paint(void);
uint8_t *rtw_vk_pixels(void);
uint8_t *rtw_out(void);                /* answers and keys; taken after each call */
uint32_t rtw_out_length(void);
void     rtw_out_clear(void);
```

A full answer buffer is reported; nothing is cut in half.

**Page and extension.** The extension host starts the program and passes bytes by `postMessage`. `ArrayBuffer`
values pass well when `engines.vscode` is 1.57 or later (`index.d.ts`, `Webview.postMessage`); nd-lang's is
1.82 (`package.json:18`). Messages reach only a live webview, visible or kept by `retainContextWhenHidden`
(same text): use it, as nd-lang's settings page does, or bytes are lost; its documentation names the memory
cost. Rejected: the core in the extension host with the page showing pixels (every blink crosses the pipe).

**Security policy.** Without `'wasm-unsafe-eval'` in script-src, WebAssembly is blocked (MDN, CSP script-src,
"Unsafe WebAssembly execution"): `default-src 'none'; style-src ${cspSource} 'unsafe-inline'; script-src
'nonce-N' 'wasm-unsafe-eval'`. VS Code's webview guide is silent on wasm. Send the .wasm bytes in the first
message instead of fetching them: no connect-src, and no difference in remote sessions.

**Keys.** VS Code's webview wrapper listens for keydown on the page's window and forwards each key to the
workbench (`vscode` repository, `webview/browser/pre/index.html`, `handleInnerKeydown`, `forwardKeyEvent
('did-keydown', e)`), so shortcuts fire while a page has the focus; it also cancels the browser's undo, print,
find and save and, on the desktop, copy and paste. The listener is added without capture
(`addEventListener('keydown', handleInnerKeydown)`), so a page that calls `stopPropagation()` on its canvas
should keep the key: **inference, the first thing to test.** Whether desktop menu shortcuts pass the page at all
is unknown. For a key that cannot be kept: a `contributes.keybindings` entry with `when: activeWebviewPanelId ==
'ndlangTdv'` (a documented context key) that posts it to the page. `KeyboardEvent.code` gives the position,
`key` the text; AltGr is text. The canvas has `tabindex=0` and takes the focus on pointer down; a frame shows
who has the keys. Pointer events, mouse and touch, go to `rtw_vk_down`.

**Remote, WSL, vscode.dev.** A webview runs on the user's machine or in the browser even for a workspace
extension, and message passing is the way to it (VS Code, "Supporting Remote Development"). A key then makes
a round trip to the WSL host. A web extension has no child processes ("Web Extensions") and needs a `browser`
entry, which nd-lang lacks (`package.json:34`, `main`). There the terminal would run but no program, unless
nd100x's WASM runs in the page. Not proposed now.

**First user: nd-lang.** "Run" is a task today (`ShellExecution`, `src/extension.ts:115`; on Windows `wsl.exe --
planc-run`, `src/plancrun.ts:100`) in VS Code's xterm. `planc-run --terminal` (`src/run/planc_run.c:885`) reads the
emulator's log every 50 ms and cuts the program's text out by rules: not a raw byte stream. The webview needs
one: pipes on `nd500x --monitor` or `nd100x --shell`, or TCP to nd100x's telnet. Which gives bytes untouched is
not verified: measure first. Pipes need no native module; a real pty would.

**Against the TypeScript RetroTerm in a webview.** It exists (217 KB of JavaScript) and could be shown soonest.
WASM gains: the same emulator as sintranx and the SDL programs, one set of tests, the cases of
`tests/known-differences.txt` as the manuals have them, the same pixels everywhere, a smaller file. WASM costs: the
glue, C that is harder to debug in a page, and waiting for the renderer. No visible speed gain is expected
(inference). Recommendation: **WASM**: the owner asked for it, and TypeScript here would be a second emulator
to keep.

## 5. The on-screen keyboard

Places, hit test, press and sticky keys are in `rt_vkeyboard.h`. A drawing, in this library:

```c
/* rt_vk_render.h, in short; built with a scale in percent instead of an area to fit in */
int rt_vk_render(const RtVKeyboard *kb, const RtLampState *lamps, int percent, uint32_t now_ms,
                 const RtSurface *s);              /* labels not shown whole, or an error */
int rt_vk_render_at(int percent, int x, int y);    /* key index, or RT_KEYS_E_UNKNOWN */
```

- Keys are rectangles in the white, orange and brown of the C# emulator, darker when on or held; lamps as discs;
  labels in the ROM font at whole scales. The C# draws the key tops as circles and pills and its labels with the
  system's font. The 14 label characters that the ROM has not (guillemets, Icelandic letters, double arrows and a
  few more) and the drawing of key E13 are small glyphs in `vk_render.c`. At 100 percent every label of the 12
  layouts is whole (tested); below it long ones are cut.
- **Size:** 1579 x 455 units. In the width of a 1280 screen that is 0.81, 369 high, a key 49 pixels. Below
  about 0.5 (a key 30) labels do not fit (inference).
- **Pressing:** down: hit test, `rt_vkeyboard_press`, held set; up: held cleared. A second finger is ignored until
  the first is up. Repeat uses the host's clock and only when `RtState.auto_repeat`. A host key lights its TDV key
  by `rt_keys_find_host`.
- SHIFT and CTRL until the next key, CAPS and LOCK until pressed again: the library's state. One RtVKeyboard per
  terminal, so CAPS in one window is not CAPS in another. Host keys get `rt_vkeyboard_mods` too.
- Layout: `RtVKeyboard.language`, 12 layouts, default after the terminal's national set, chosen per window.
- PUSH: `rt_term_push_key`. LOCAL keys: CLEAR calls `rt_term_clear_key`; the others (print, menu, BREAK, on and off
  line) are the host's, and one it lacks is reported to the user.

| Client | Shown how |
|---|---|
| sintranx | a window of its own **drawn by `main.c`**, a new content kind, opened from the start menu. Keys go to the terminal last in front. It must not take the focus: today a click raises its window (`desktop/wm.c:751`) and the front window has the keys (`wm.c:435`), so the window manager needs a "takes no focus" flag and an "above the others" rule. **Not MON 175B:** a program's window is raised and gets the focus, its drawing areas take line and text records and no pixels (`window-call-design.md` 10, 19), and a program would have to put keys into another's terminal |
| clean SDL | below the screen in the same window, a second texture, shown and hidden by a key; the window grows |
| pixel buffer | the two functions above; it decides where |
| VS Code | a second canvas under the first, hidden until a button shows it |
| web page | the TypeScript one, until 4.4 changes |

On sintranx's 1600 x 1000 desktop a terminal at scale 2 takes 724 of 968 rows; the 244 left cannot hold the 369 of a
keyboard of equal width. It overlaps, or the terminal goes to scale 1.5: hence a window that can be moved.

## 6. Steps

Each starts with the test named, seen to fail. R is this repository's `src/c/`, S sintranx, V nd-lang `vscode-npl`.

| # | Where | Step | First failing test |
|---|---|---|---|
| 1 | R | row versions, model, size and init, no stdio | two readers copy one terminal; the second still sees what the first copied |
| 2 | R | `rt_term_copy`, `rt_screen_text` | after 'A' in row 3 only row 3 is copied; Norwegian `[` comes out as AE |
| 3 | R | `gen-fonts.mjs`, tables | glyph 41 equals `FontTDV2200.ts`; U+23BA is ROM row 10, not 0F; capital O-umlaut is not glyph 8 |
| 4 | R | renderer: plain cells | 'A' at 0,0 gives the glyph's pixels; the padding of a wide stride is untouched |
| 5 | R | attributes, sizes, cursor, blink, 132, selection | golden PPM per case, compared whole; between 499 and 500 ms the blinking cell changes, and at 499 `next` says 1 |
| 6 | R | `rt_shot` | `printf A` gives the PPM of step 4 |
| 7 | R | keyboard drawing, lamps, held | the middle of F54 gives F54; SHIFT on differs from off only in the two SHIFT keys |
| 8 | R | SDL3 and SDL2 examples | SDL's dummy video driver, one frame read back equals `rt_shot` |
| 9 | S | console on RtTerm, answers, keys, silent ssh | `ESC [ 6 n` from a program puts `ESC [ 1 ; 1 R` in its keys; on an ssh line nothing |
| 10 | S | texture, 640 x 350, type 93, MCP text | after `ESC [ 2 ; 5 H X` the MCP screen has X at row 2 column 5; MON 16B gives 93 |
| 11 | S | keyboard window | a click on a function key puts its bytes in the front terminal; the focus is unchanged |
| 12 | R | WASM module | node feeds step 5's bytes: same pixels as native; no imports; same memory size after 10 MB |
| 13 | V | measure the raw byte path | a program writes `ESC [ 6 n`, reads, and shows the answer |
| 14 | V | webview, keys, keyboard | in the VS Code test host CTRL-P and F1 reach the program and no VS Code command runs |
| 15 | V | policy, hidden tab, WSL | bytes sent while the tab is hidden are on the screen when shown; without `wasm-unsafe-eval` the page says why |

## 7. Questions for the owner

1. **When a line is longer than 80 characters, should sintranx windows go on at the next line, or stop at the last
   column as a TDV does by default?** Recommendation: go on at the next line, as the windows do today; the TDV has
   it as a setting (2215 4.2.7) and long lines stay readable.
2. **The letter shapes come from dumps of the Tandberg and DEC character chips, with no note of where they were
   read. May they go into the C library and the published VS Code extension?** They are in this repository and the
   C# program already. Recommendation: yes, with a paragraph of origin that only the owner can write.

Needs no answer: one renderer; 32-bit pixels; 8 x 14 cells, 1280 x 700 by default; VT100 pixels twice as tall;
half-second blink; no smooth scroll; the keyboard as a window drawn by main.c; TDV2200 as the default window;
SDL2 and SDL3 as example programs; TypeScript stays for the nd100x page; WASM in VS Code; a webview panel;
Emscripten; a drawn capital O-umlaut.
