/*
 * gen-fonts.mjs - writes the VT100 font of src/web/shared/fonts as a C file.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 *   src/c/shared/terminal/font_vt100.c    FontVT100.ts, 128 glyphs
 *
 * The TDV 2200 font is no longer made here: src/c/tools/gen-tdv-font.py makes
 * src/c/shared/terminal/font_tdv2200.c from the character ROM itself (FontTDV2200.ts differs from
 * the ROM in 36 pictures, checked on 18 December 2026).
 *
 * Run from anywhere: node src/c/tools/gen-fonts.mjs [--check]
 * --check writes nothing and ends with status 1 when a file differs from what would be written.
 * Needs the esbuild package of this repository (npm install).
 */
import { readFileSync, writeFileSync } from 'fs';
import { dirname, join } from 'path';
import { fileURLToPath } from 'url';
import { createRequire } from 'module';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
const require = createRequire(join(root, 'src', 'web', 'package.json'));
const esbuild = require('esbuild');

const built = await esbuild.build({
  stdin: {
    contents: "export * from './src/web/shared/fonts/FontVT100';",
    resolveDir: root, loader: 'ts',
  },
  bundle: true, write: false, format: 'esm', target: 'es2020',
});
const ts = await import('data:text/javascript;base64,' +
  Buffer.from(built.outputFiles[0].text).toString('base64'));

/** The rows of a glyph that are drawn; a row of more than 8 pixels or ink below them is a fault. */
function rowsOf(bits, height, what) {
  const all = [...bits];
  if (all.some((row) => row > 0xFF) || all.slice(height).some((row) => row !== 0)) {
    throw new Error(`${what}: does not fit in 8 x ${height}`);
  }
  return all.slice(0, height);
}

function source(name, text, table, size, glyphs) {
  let out = `/*
 * ${name} - ${text}
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Written by src/c/tools/gen-fonts.mjs; not edited by hand. One byte a row, the left pixel is bit
 * 7.
 */
#include "font_internal.h"

// clang-format off
const uint8_t ${table}[${size}] =
{
`;
  glyphs.forEach((rows, index) => {
    const bytes = rows.map((row) => '0x' + row.toString(16).toUpperCase().padStart(2, '0'));
    out += `    {${bytes.join(', ')}}, /* ${index} */\n`;
  });
  return out + '};\n// clang-format on\n';
}

const vt = new ts.FontVT100();
const vtRom = [];
for (let i = 0; i * vt.height < vt.glyphs.length; i++) {
  vtRom.push(rowsOf(vt.glyphs.slice(i * vt.height, (i + 1) * vt.height), vt.heightToUse,
    `VT100 glyph ${i}`));
}

const files = [
  ['font_vt100.c', source('font_vt100.c', 'the character ROM of the VT100.',
    'g_rt_font_vt100', 'RT_VT_GLYPHS][RT_VT_HEIGHT', vtRom)],
];
let status = 0;
for (const [name, text] of files) {
  const path = join(root, 'src', 'c', 'shared', 'terminal', name);
  if (!process.argv.includes('--check')) {
    writeFileSync(path, text);
    continue;
  }
  let now = '';
  try { now = readFileSync(path, 'utf8'); } catch { /* a missing file differs */ }
  if (now !== text) {
    console.error(`src/c/shared/terminal/${name} differs from what gen-fonts.mjs writes`);
    status = 1;
  }
}
process.exit(status);
