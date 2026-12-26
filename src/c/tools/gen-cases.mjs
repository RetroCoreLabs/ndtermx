// gen-cases.mjs - write src/c/tests/cases.txt: byte streams and the state the TypeScript emulators
// reach with them. The streams are the sequences of src/web/tests/fixtures and seeded random ones.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RetroTerm Contributors
//
// Run from the repository: node src/c/tools/gen-cases.mjs [--check]

import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createRequire } from 'node:module';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
const { build } = createRequire(join(root, 'src', 'web', 'package.json'))('esbuild');
const outFile = join(root, 'src', 'c', 'tests', 'cases.txt');

const entry = `
export { TerminalEmulatorBase } from './src/web/shared/emulators/TerminalEmulatorBase';
export { TDV2200Emulator } from './src/web/shared/emulators/tdv/TDV2200Emulator';
export { ALL_VT100_SEQUENCES } from './src/web/tests/fixtures/vt100-sequences';
export { ALL_TDV_SEQUENCES } from './src/web/tests/fixtures/tdv-sequences';
export * as spec from './src/web/tests/fixtures/tdv-spec-database';
`;

async function loadSources() {
  const result = await build({
    stdin: { contents: entry, resolveDir: root, loader: 'ts' },
    bundle: true, write: false, format: 'esm', platform: 'node',
  });
  const code = Buffer.from(result.outputFiles[0].text).toString('base64');
  return import(`data:text/javascript;base64,${code}`);
}

const ts = await loadSources();

// Rows of text with a rendition, a wide gap and the cursor in the middle of the screen.
const prologue = '\x1b[1;1HABCDEFGHIJKLMNOPQRSTUVWXYZ\x1b[2;1Hline two' +
  '\x1b[5;3H\x1b[7mreverse\x1b[0m' +
  '\x1b[10;1H0123456789012345678901234567890123456789\x1b[11;1Heleven\x1b[12;1Htwelve' +
  '\x1b[23;1Hrow23\x1b[24;1Hrow24\x1b[10;20H';
const epilogue = 'Xy';

function hex(bytes) {
  return Buffer.from(bytes).toString('hex');
}

function makeEmulator(model) {
  return model === 'tdv2200' ? new ts.TDV2200Emulator(80, 25)
    : new ts.TerminalEmulatorBase(80, 24);
}

// The same text as tests/test_parity.c writes; change both together.
function dump(model, bytes) {
  const emulator = makeEmulator(model);
  const sent = [];
  let bells = 0;
  let title = '';

  emulator.onDataToSend.on((data) => { sent.push(...data); });
  emulator.onBell.on(() => { bells++; });
  emulator.onTitleChanged.on((text) => { title = text; });
  emulator.processData(Uint8Array.from(bytes));

  const { cursor, buffer } = emulator;
  const lines = [`cursor ${cursor.row} ${cursor.column} ${cursor.visible ? 1 : 0}`,
    `sent ${hex(sent)}`, `bell ${bells}`, `title ${title}`];
  for (let row = 0; row < buffer.height; row++) {
    const text = dumpRow(buffer, row) + dumpSize(buffer, row);
    if (text !== '') {
      lines.push(`row ${row}${text}`);
    }
  }
  return lines;
}

// The line size, read in the last column, where the cases do not write.
function dumpSize(buffer, row) {
  const bits = buffer.getCell(row, buffer.width - 1).attributes & 0xE00;
  if (bits === 0) {
    return '';
  }
  return ` size ${(bits & 0x400) !== 0 ? 2 : (bits & 0x800) !== 0 ? 3 : 1}`;
}

function dumpRow(buffer, row) {
  let text = '';
  let previous = '';

  for (let col = 0; col < buffer.width; col++) {
    const cell = buffer.getCell(row, col);
    const attrs = cell.attributes & ~0xE00; // line sizes are compared on their own
    const pen = `${attrs.toString(16)},${cell.foreground._packed >>> 0}` +
      `,${cell.background._packed >>> 0},${cell.fontNumber}`;
    const code = cell.codepoint === 0 ? 0x20 : cell.codepoint;

    if (code === 0x20 && pen === '0,0,0,0') {
      previous = '';
      continue;
    }
    if (pen !== previous) {
      text += ` ${col}:${pen}:`;
      previous = pen;
    } else {
      text += ',';
    }
    text += code.toString(16);
  }
  return text;
}

const cases = [];

function addCase(id, model, text) {
  const bytes = Buffer.from(text, 'latin1');
  cases.push([`case ${id} ${model} ${hex(bytes)}`, ...dump(model, bytes), 'end'].join('\n'));
}

function slug(text) {
  return text.replace(/[^A-Za-z0-9]+/g, '-').replace(/^-|-$/g, '');
}

function addFixtures() {
  ts.ALL_VT100_SEQUENCES.forEach((item, i) => {
    const id = `${i}-${slug(item.name)}`;
    addCase(`vt100.vt.${id}`, 'vt100', prologue + item.seq + epilogue);
    addCase(`tdv2200.vt.${id}`, 'tdv2200', prologue + item.seq + epilogue);
  });
  ts.ALL_TDV_SEQUENCES.forEach((item, i) => {
    if (item.level !== '2215') {
      const id = `${i}-${slug(item.name)}`;
      addCase(`tdv2200.tdv.${id}`, 'tdv2200', prologue + item.seq + epilogue);
    }
  });
}

// The answers and modes of tdv-spec-database.ts; the expected values there are in the C test.
function addSpec() {
  addCase('spec.da', 'tdv2200', '\x1b[c');
  addCase('spec.da2', 'tdv2200', '\x1b[>c');
  addCase('spec.decid', 'tdv2200', '\x1bZ');
  addCase('spec.dsr', 'tdv2200', '\x1b[5n');
  addCase('spec.cpr', 'tdv2200', '\x1b[7;9H\x1b[6n');
  for (const letter of 'INSG') {
    addCase(`spec.iso646-${letter}`, 'tdv2200', `\x1b%${letter}#@[\\]^\`{|}~`);
  }
  for (const size of '3456') {
    addCase(`line.vt100-${size}`, 'vt100', `[5;5Hab#${size}cd`);
    addCase(`line.tdv2200-${size}`, 'tdv2200', `[5;5Hab#${size}cd`);
  }
  for (const mode of ts.spec.TDV_PRIVATE_MODES) {
    const number = mode.id;
    addCase(`spec.mode-${number}-set`, 'tdv2200', `${prologue}\x1b[?${number}h${epilogue}`);
    addCase(`spec.mode-${number}-reset`, 'tdv2200', `${prologue}\x1b[?${number}l${epilogue}`);
  }
}

// A fixed generator, so the file is the same on every machine (xorshift).
let seed = 0x2200;
function random(limit) {
  seed ^= seed << 13;
  seed ^= seed >>> 17;
  seed ^= seed << 5;
  return (seed >>> 0) % limit;
}

function randomToken() {
  const at = () => `\x1b[${1 + random(24)};${1 + random(60)}H`;
  switch (random(13)) {
    case 0: return `${at()}\x1b[${['', '0', '1', '2'][random(4)]}J`;
    case 1: return `${at()}\x1b[${['', '0', '1', '2'][random(4)]}K`;
    case 2: return `${at()}\x1b[${1 + random(5)}@`;
    case 3: return `${at()}\x1b[${1 + random(5)}P`;
    case 4: return `${at()}\x1b[${1 + random(5)}X`;
    case 5: return `${at()}\x1b[${1 + random(3)}L`;
    case 6: return `${at()}\x1b[${1 + random(3)}M`;
    case 7: return `\x1b[0m\x1b[${[0, 2, 4, 5, 7, 8][random(6)]}m`;
    case 8: return `${at()}\x1b[${1 + random(4)}${'ABCD'[random(4)]}`;
    case 9: return `${at()}\r\n`;
    case 10: return `${at()}\t`;
    case 11: return `${at()}\x08\x08`;
    default: return '';
  }
}

function addRandom(model, count) {
  for (let n = 0; n < count; n++) {
    let text = '';
    for (let i = 0; i < 30; i++) {
      text += `\x1b[${1 + random(24)};${1 + random(60)}H`;
      for (let k = 1 + random(8); k > 0; k--) {
        text += String.fromCharCode(0x21 + random(0x5D));
      }
      text += randomToken();
    }
    addCase(`random.${model}.${n}`, model, text);
  }
}

addFixtures();
addSpec();
addRandom('vt100', 100);
addRandom('tdv2200', 100);

const heading = '# Written by src/c/tools/gen-cases.mjs from src/web; do not edit.';
const output = `${heading}\n${cases.join('\n')}\n`;

if (process.argv.includes('--check')) {
  if (readFileSync(outFile, 'utf8') !== output) {
    console.error('src/c/tests/cases.txt is not what gen-cases.mjs writes');
    process.exit(1);
  }
  console.log(`${cases.length} cases, file is current`);
} else {
  writeFileSync(outFile, output);
  console.log(`${cases.length} cases written`);
}
