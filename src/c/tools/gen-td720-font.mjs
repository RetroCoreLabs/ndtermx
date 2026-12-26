/*
 * gen-td720-font.mjs - writes src/c/shared/terminal/td720_font.c, the TD720 board's ROM fonts, from
 * the C# RetroTerm's table (src/RetroTerm.Core/Terminal/Graphics/Td720TextFont.Table.cs), which was
 * extracted from board ROM U53 (067142, SHA1 ee38acc9d45aeada6c78ef8f8a297df2a001168b).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Run: RETROTERM_CS=<the C# RetroTerm checkout> node src/c/tools/gen-td720-font.mjs [--check]
 * --check writes nothing and ends with status 1 when the file differs.
 */
import { readFileSync, writeFileSync } from 'fs';
import { dirname, join } from 'path';
import { fileURLToPath } from 'url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
const cs = process.env.RETROTERM_CS;
if (!cs) {
  console.error('RETROTERM_CS is not set: the folder of the C# RetroTerm checkout');
  process.exit(2);
}
const source = readFileSync(join(cs, 'src', 'RetroTerm.Core', 'Terminal', 'Graphics',
  'Td720TextFont.Table.cs'), 'utf8');

const FONTS = 5;
const CHARS = 95; /* 20h to 7Eh */
const ROWS = 6;
const COLS = 7;

/* "...#...|...#...|..." rows top first -> six bytes bottom row first, bit 6 the left dot */
const entries = [...source.matchAll(/"([.#|]{47})"/g)].map((m) => m[1]);
if (entries.length !== FONTS * CHARS) throw new Error(`found ${entries.length} entries`);
const drops = [...source.slice(source.indexOf('s_drop')).matchAll(/\b(true|false)\b/g)]
  .map((m) => m[1] === 'true');
if (drops.length !== FONTS * CHARS) throw new Error(`found ${drops.length} drop flags`);

let body = '';
for (let f = 0; f < FONTS; f++) {
  body += `    {\n`;
  for (let c = 0; c < CHARS; c++) {
    const rows = entries[(f * CHARS) + c].split('|');
    const bytes = [];
    for (let r = ROWS - 1; r >= 0; r--) {
      let v = 0;
      for (let x = 0; x < COLS; x++) v = (v << 1) | (rows[r][x] === '#' ? 1 : 0);
      bytes.push('0x' + v.toString(16).toUpperCase().padStart(2, '0') + 'u');
    }
    const ch = String.fromCharCode(0x20 + c);
    const name = (ch === '\\' || ch === '*' || ch === '/') ? `${(0x20 + c).toString(16)}h` : ch;
    body += `        {${bytes.join(', ')}}, /* ${name} */\n`;
  }
  body += `    },\n`;
}
let dropText = '';
for (let f = 0; f < FONTS; f++) {
  let bits = '';
  for (let c = 0; c < CHARS; c++) bits += drops[(f * CHARS) + c] ? '1' : '0';
  dropText += `    "${bits.slice(0, 48)}"\n    "${bits.slice(48)}",\n`; /* lines within 100 columns */
}

const out = `/*
 * td720_font.c - the TD720 graphics board's ROM fonts 0 to 4, written by
 * src/c/tools/gen-td720-font.mjs from the C# RetroTerm's Td720TextFont.Table.cs (board ROM U53,
 * 067142, SHA1 ee38acc9d45aeada6c78ef8f8a297df2a001168b: font 0 at 296E, 1 at 3028, 2 at 326E, 3 at
 * 34B4, 4 at 36FA; every descriptor 7 columns, 6 rows, advance 9, line 10, drop FEh). Do not edit.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "td720_font.h"

/* [font][character - 20h][row from the bottom]: 7 dots, bit 6 the left one. */
const uint8_t g_td720_font[TD720_FONTS][TD720_CHARS][TD720_FONT_ROWS] = {
${body}};

/* [font]: one '1' per character drawn two rows lower (bit 7 of its first ROM byte). */
const char *const g_td720_font_drop[TD720_FONTS] = {
${dropText}};
`;

const path = join(root, 'src', 'c', 'shared', 'terminal', 'td720_font.c');
let old = null;
try { old = readFileSync(path, 'utf8'); } catch { /* not there yet */ }
if (old === out) process.exit(0);
if (process.argv.includes('--check')) { console.error(`differs: ${path}`); process.exit(1); }
writeFileSync(path, out);
console.log(`wrote ${path}`);
