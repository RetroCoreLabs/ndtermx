/*
 * check-picture.mjs - compares pictures of rt_dump with those of CanvasRenderer.ts, pixel by pixel.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   node src/c/tools/check-picture.mjs RT_DUMP FOLDER
 *
 * RT_DUMP is the program; FOLDER is where its files go. CanvasRenderer.ts runs on a canvas of this
 * file that carries out fillRect alone. Compared: plain text, inverse, underline, colours, the
 * national sets and line drawing. Not compared, because the two are drawn by different rules: bold,
 * low intensity, wide and tall lines, the cursor, the selection and inverse of the whole screen;
 * and of line drawing b, c, d, e, h and i (HT, FF, CR, LF, NL, VT), for which the TypeScript font
 * has no entry. Nor two renditions in two sequences on a TDV, nor text past column 80 there: the
 * two emulators differ.
 * Ends with 1 when a pixel differs. Needs the esbuild package of this repository (npm install).
 */
import { spawnSync } from 'child_process';
import { readFileSync, writeFileSync } from 'fs';
import { dirname, join } from 'path';
import { fileURLToPath } from 'url';
import { createRequire } from 'module';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
const { build } = createRequire(join(root, 'src', 'web', 'package.json'))('esbuild');
const [rtDump, folder] = process.argv.slice(2);

if (!rtDump || !folder) {
  console.error('usage: check-picture.mjs RT_DUMP FOLDER');
  process.exit(2);
}

const result = await build({
  stdin: {
    contents: `export { TerminalEmulatorBase } from './src/web/shared/emulators/TerminalEmulatorBase';
export { TDV2200Emulator } from './src/web/shared/emulators/tdv/TDV2200Emulator';
export { CanvasRenderer } from './src/web/shared/renderer/CanvasRenderer';`,
    resolveDir: root, loader: 'ts',
  },
  bundle: true, write: false, format: 'esm', platform: 'node',
});

/** A colour of the renderer as three numbers; anything else is a fault of this script. */
function parseColor(text) {
  const hex = /^#([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$/i.exec(text);
  const rgb = /^rgb\((\d+),\s*(\d+),\s*(\d+)\)$/.exec(text);
  if (!hex && !rgb) throw new Error(`colour ${text}`);
  return hex ? hex.slice(1).map((part) => parseInt(part, 16)) : rgb.slice(1).map(Number);
}

class Context {
  constructor(canvas) { this.canvas = canvas; this.fillStyle = '#000000'; this.globalAlpha = 1; }

  fillRect(x, y, w, h) {
    const { width, height } = this.canvas;
    const color = parseColor(this.fillStyle);
    if (this.globalAlpha !== 1 || ![x, y, w, h].every(Number.isInteger)) {
      throw new Error('fillRect with alpha or with a part of a pixel');
    }
    for (let py = Math.max(0, y); py < Math.min(height, y + h); py++) {
      for (let px = Math.max(0, x); px < Math.min(width, x + w); px++) {
        this.pixels.set(color, (py * width + px) * 3);
      }
    }
  }

  measureText() { return { width: 8 }; }
}

class Canvas {
  constructor() { this.style = {}; this.context = new Context(this); this._w = 0; this._h = 0; }
  getContext() { return this.context; }
  resize() { this.context.pixels = new Uint8Array(this._w * this._h * 3); }
  get width() { return this._w; }
  set width(value) { this._w = value; this.resize(); }
  get height() { return this._h; }
  set height(value) { this._h = value; this.resize(); }
}

globalThis.document = { createElement: () => new Canvas() };
globalThis.window = { setInterval: () => 0, devicePixelRatio: 1 };
globalThis.ResizeObserver = class { observe() {} };
globalThis.requestAnimationFrame = () => 0;

const ts = await import('data:text/javascript;base64,' +
  Buffer.from(result.outputFiles[0].text).toString('base64'));
const theme = { foreground: '#00ff88', background: '#001911', cursor: '#00ff88' };

function tsPicture(model, bytes) {
  const [rows, height] = model === 'tdv2200' ? [25, 14] : [24, 10];
  const container = { clientWidth: 640, clientHeight: rows * height, appendChild() {} };
  const emulator = model === 'tdv2200' ? new ts.TDV2200Emulator(80, 25)
    : new ts.TerminalEmulatorBase(80, 24);
  const renderer = new ts.CanvasRenderer(container, 80, rows, theme);
  renderer.setUseBitmapFont(true, model);
  emulator.processData(Uint8Array.from(bytes));
  renderer.render(emulator.buffer, emulator.cursor);
  const { canvas } = renderer;
  return { width: canvas.width, height: canvas.height, pixels: canvas.context.pixels };
}

function cPicture(model, bytes) {
  const [input, output] = ['picture.bin', 'picture.ppm'].map((name) => join(folder, name));
  writeFileSync(input, bytes);
  const run = spawnSync(rtDump, [model, input, output], { encoding: 'utf8' });
  if (run.status !== 0) throw new Error(`rt_dump: ${run.status} ${run.stderr}`);
  const file = readFileSync(output);
  const header = /^P6\n(\d+) (\d+)\n255\n/.exec(file.subarray(0, 40).toString('latin1'));
  const [width, full] = [Number(header[1]), Number(header[2])];
  const all = file.subarray(header[0].length);
  if (model === 'tdv2200') return { width, height: full, pixels: all };
  // rt_dump draws each row of a VT100 twice; TypeScript once
  const pixels = new Uint8Array(all.length / 2);
  const rowOf = (y) => all.subarray(y * width * 3, (y + 1) * width * 3);
  for (let y = 0; y < full; y += 2) {
    if (Buffer.compare(rowOf(y), rowOf(y + 1)) !== 0) throw new Error(`rows ${y} and ${y + 1}`);
    pixels.set(rowOf(y), (y / 2) * width * 3);
  }
  return { width, height: full / 2, pixels };
}

const off = '\x1b[?25l';
const codes = Array.from({ length: 95 }, (_, i) => String.fromCharCode(32 + i)).join('');
const ascii = `${codes.slice(0, 60)}\x1b[3;1H${codes.slice(60)}`;
const lines = '`afgjklmnopqrstuvwxyz{|}~';
const colors = [...Array(8).keys()].map((i) =>
  `\x1b[${30 + i}mF\x1b[0;${40 + i}mB\x1b[0;${90 + i}mH\x1b[0m`).join('') +
  [16, 21, 123, 196, 231, 232, 244, 255].map((i) =>
    `\x1b[38;5;${i}mX\x1b[0;48;5;${i}mY\x1b[0m`).join('') + '\x1b[38;2;1;2;3mZ\x1b[0m';
const shared = [
  ['plain text', `A${off}\x1b[2;1H${ascii}\x1b[24;70Hlast`],
  ['inverse', `A${off}\x1b[2;1H\x1b[7m${ascii}\x1b[0m`],
  ['underline', `A${off}\x1b[2;1H\x1b[4mABC def\x1b[0m\x1b[7mGHI\x1b[0m`],
];
const cases = [
  ...shared.map(([name, text]) => ['tdv2200', name, text]),
  ...shared.map(([name, text]) => ['vt100', name, text]),
  ['vt100', 'colours', `A${off}\x1b[2;1H${colors}`],
  ['vt100', 'line drawing', `A${off}\x1b[2;1H\x1b(0${lines}\x1b(B`],
  ...[...'INSG'].map((set) =>
    ['tdv2200', `national set ${set}`, `A${off}\x1b%${set}\x1b[2;1H${ascii}`]),
];

let failed = 0;
for (const [model, name, text] of cases) {
  const bytes = Buffer.from(text, 'latin1');
  const [a, b] = [tsPicture(model, bytes), cPicture(model, bytes)];
  let different = 0;
  let first = '';
  if (a.width !== b.width || a.height !== b.height) {
    different = 1;
    first = `size ${a.width} x ${a.height} and ${b.width} x ${b.height}`;
  }
  for (let i = 0; first.startsWith('size') === false && i < a.pixels.length; i += 3) {
    if ([0, 1, 2].some((k) => a.pixels[i + k] !== b.pixels[i + k])) {
      different++;
      const pixel = i / 3;
      first ||= `${pixel % a.width},${Math.floor(pixel / a.width)}: TS ` +
        `${[...a.pixels.subarray(i, i + 3)]}, C ${[...b.pixels.subarray(i, i + 3)]}`;
    }
  }
  const ink = new Set(a.pixels).size > 3;
  failed += different !== 0 || !ink ? 1 : 0;
  console.log(`${different === 0 && ink ? 'equal' : 'DIFFERENT'} ${model} ${name}` +
    (different ? ` - ${different} pixels, first ${first}` : '') + (ink ? '' : ' - empty'));
}
console.log(`${cases.length} pictures, ${failed} different`);
process.exit(failed === 0 ? 0 : 1);
