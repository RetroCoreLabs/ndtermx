# The web library: @retroterm/web

**The terminal in a web page of your own.** A TypeScript library that draws a TDV 2200, a TDV 2215 or a VT100 in
the browser, with the Tandberg keyboard on screen. For programmers: it is a building block, not a finished program.

**The demo page in a browser.** The buttons at the top only try things out; the terminal is in the middle and
the TDV 2200 keyboard at the bottom.

![The web library in a browser: the demo page with a SINTRAN III screen and the TDV 2200 keyboard in Norwegian.](images/readme/web.png)

## Why use it

- **Visitors need nothing.** An emulator, a museum page or a machine on the network can be used straight from the browser.
- **It knows the Norsk Data keys and letters**, which a normal web terminal does not.
- **It has the ways of xterm.js**, so a page written for that needs few changes.

The library draws the screen and gives you the keys. It does not connect to anything: a browser cannot open
telnet or a serial line by itself, so your page or server brings the bytes.

## Try it

You need Node.js 20 or 22. From the repository root:

```bash
cd src/web
npm ci
npm run build
node demo/serve.mjs      # then open http://localhost:3000
```

1. Choose TDV2200 at the top.
2. Choose a test, press Run, and look at the character sets or the lamps.
3. Press Virtual Keyboard, choose a language, and click the keys.
4. Press Printer to see what the TDV 2200 has sent to its printer, and save it as a text file.

## Features

- **VT100/ECMA-48** — Full VT100 terminal emulation with ANSI colors, cursor control, scrolling regions, and line drawing
- **TDV2215** — Tandberg TDV2215 emulation with character sets, protected areas, work areas, and LED indicators
- **TDV2200** — Tandberg TDV2200 emulation, checked against 653 measured byte sequences of the original terminal's ROM program: attribute marks, underline and SGR renditions, privacy message, national letters
- **ND-1200** — the TDV2200 plus the rectangles, work areas and scroll regions of the ND-1200, which the TDV2200 does not have
- **Canvas2D Rendering** — Efficient dirty-rect rendering with CSS scaling (no re-render on resize)
- **Bitmap Fonts** — Authentic pixel-perfect ROM bitmap fonts for all emulators: VT100 (8x10), TDV2200 (8x16), TDV2215 (9x14)
- **Virtual Keyboard** — SVG-based TDV keyboard with all special keys, 12 national layouts
- **Selection & Clipboard** — Click-drag text selection with Clipboard API integration
- **Search** — Scrollback buffer search with match highlighting
- **Bell Sound** — Web Audio API beep for BEL character (0x07)
- **xterm.js-Compatible API** — Drop-in replacement for basic xterm.js usage

## Installation

The library is not on npm. Build it (see [Try it](#try-it)); the files are then in `src/web/dist/`: `retroterm.js` for a
`<script>` tag, `retroterm.esm.js` for `import`, `retroterm.css`, and the types. To use it in another project:

```bash
npm install <folder of this repository>/src/web
```

## Quick Start

```html
<div id="terminal" style="width: 800px; height: 500px;"></div>
<script src="retroterm.js"></script>
<script>
  const term = new RetroTerm.Terminal({
    rows: 24,
    cols: 80,
    theme: RetroTerm.Themes.green,
  });
  term.open(document.getElementById('terminal'));

  // Write output
  term.write('Hello, RetroTerm!\r\n');

  // Handle keyboard input
  term.onKey((ev) => {
    // Send ev.key to host
  });
</script>
```

### ES Module Usage

```typescript
import { Terminal, Themes, FitAddon } from '@retroterm/web';

const term = new Terminal({
  rows: 24,
  cols: 80,
  theme: Themes.green,
});

const container = document.getElementById('terminal')!;
term.open(container);

const fitAddon = new FitAddon();
term.loadAddon(fitAddon);
fitAddon.fit();

// Switch to TDV2200 emulation
term.setEmulatorType('tdv2200');
```

## API

### Terminal

```typescript
class Terminal {
  constructor(opts?: TerminalOptions);

  // Properties
  element: HTMLElement;
  rows: number;
  cols: number;
  options: TerminalOptions;

  // Lifecycle
  open(container: HTMLElement): void;
  dispose(): void;
  focus(): void;

  // I/O
  write(data: string | Uint8Array): void;
  onKey(handler: (ev: { key: string; domEvent: KeyboardEvent }) => void): IDisposable;
  onData(handler: (data: Uint8Array) => void): IDisposable;

  // Display
  refresh(start: number, end: number): void;
  resize(cols: number, rows: number): void;

  // Emulator
  setEmulatorType(type: 'vt100' | 'tdv2215' | 'tdv2200' | 'nd1200'): void;
  getEmulator(): TerminalEmulatorBase;

  // Compatibility
  loadAddon(addon: any): void;
}
```

### Themes

Built-in color themes:

```typescript
import { Themes } from '@retroterm/web';

Themes.green;      // Classic green-on-black
Themes.amber;      // Amber phosphor
Themes.white;      // White on black
Themes.blue;       // Blue terminal
Themes.paperwhite; // Black on white (paper)
```

### Virtual Keyboard

```typescript
import { VirtualKeyboard } from '@retroterm/web';

const vk = new VirtualKeyboard(document.getElementById('keyboard-container')!);
vk.attachTerminal(term, 'Terminal 1');
vk.show();
```

## Terminal Types

| Feature | VT100 | TDV2215 | TDV2200 | ND-1200 |
|---------|-------|---------|---------|---------|
| ANSI Colors | 256 + RGB | 256 + RGB | No, as the terminal | No |
| Character Sets | ASCII + Line Drawing | 4 sets + 4 national variants | 4 sets + 12 national variants | as TDV2200 |
| Protected Areas | No | Yes | No | Yes |
| Work Areas | No | Yes | No | Yes |
| LED Indicators | No | Yes | Yes | Yes |
| Push Keys | No | Yes | Yes | Yes |
| Rectangle Ops | No | Yes | No | Yes |
| Bitmap Font | Yes (8x10) | Yes (9x14) | Yes (8x16) | Yes (8x16) |
| ISO 646 Variants | No | 4 | 12 | 12 |

## Documentation

Every class and function is in the [API reference](https://retrocorelabs.github.io/ndtermx/reference/).

## Development

```bash
cd src/web

# Install dependencies
npm install

# Run tests
npm test

# Type check
npm run typecheck

# Build
npm run build

# Dev server with watch
npm run dev
```

## C Library

`src/c/` holds the TDV2200 (80x25, SINTRAN terminal type 93) and VT100 (80x24, type 6) emulation in C11:
host bytes in, a grid of cells, changed rows, lamps and answers out. The API is in
`src/c/shared/terminal/include/retroterm/rt_term.h`. It draws nothing and holds no font data. It follows the Tandberg and
Norsk Data manuals where they differ from the TypeScript emulators; `src/c/tests/known-differences.txt`
lists those cases with the manual's section.

```bash
cmake -S src/c -B <build> && cmake --build <build>
cd <build> && ctest

# After a change of src/web/tests/fixtures or of an emulator in src/web/shared/emulators
node src/c/tools/gen-cases.mjs
```

## Browser Support

- Chrome 90+
- Firefox 90+
- Safari 15+
- Edge 90+

## License

MIT
