/*
 * gen-pc-keymap.mjs - writes the PC key map Ronny decided (src/shared/spec/tdv2200/pc-keymap.json)
 * into the two programs that use it, so the map is kept in one place:
 *
 *   src/c/shared/terminal/keys_pc_map.c         the C library's table (keys.c, rt_keys_find_host,
 *   _alt and _ctrl) src/web/shared/keyboard/PcKeymap.ts    the web terminal's table
 *   (TDV2200KeyRegistry.ts) docs/c/pc-keymap.md         the map as a table, for people
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 *
 * Run from anywhere: node src/c/tools/gen-pc-keymap.mjs [--check]
 * --check writes nothing and ends with status 1 when a file differs from what would be written.
 *
 * A PC key is given as its Windows virtual-key code (Windows SDK 10.0.26100.0 um/WinUser.h), the
 * code RT_HOST_ in src/c/shared/terminal/include/retroterm/rt_keys.h and the web's keyCode both
 * use. The keypad ENTER has none of its own: 256 + 13, RT_HOST_PAD_ENTER.
 */
import { readFileSync, writeFileSync } from 'fs';
import { dirname, join } from 'path';
import { fileURLToPath } from 'url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
const spec = JSON.parse(
  readFileSync(join(root, 'src', 'shared', 'spec', 'tdv2200', 'pc-keymap.json'), 'utf8'));

/* WinUser.h VK_ codes of the key names the spec uses. The Nordic keys are named by their place
   (RetroCore HostKey.cs); the VK_OEM_ code at that place is the one WinUser.h's US comment names. */
const NAMED = {
  Back: 0x08, Tab: 0x09, Return: 0x0D, Pause: 0x13, CapsLock: 0x14, Escape: 0x1B, Space: 0x20,
  PageUp: 0x21, PageDown: 0x22, End: 0x23, Home: 0x24, Left: 0x25, Up: 0x26, Right: 0x27,
  Down: 0x28, Insert: 0x2D, Delete: 0x2E, LWin: 0x5B, Subtract: 0x6D, Decimal: 0x6E,
  Scroll: 0x91, NordicAE: 0xBA, OemPlus: 0xBB, OemComma: 0xBC, OemMinus: 0xBD, OemPeriod: 0xBE,
  NordicPipeSection: 0xC0, NordicAA: 0xDB, NordicAposAsterisk: 0xDC, NordicDiaeresis: 0xDD,
  NordicOE: 0xDE, NordicLessGreater: 0xE2, NumPadEnter: 256 + 0x0D,
};

function vkOf(pcKey) {
  const name = pcKey.split('/')[0]; /* "PageUp/Prior": the first name */
  if (name in NAMED) return NAMED[name];
  if (/^[A-Z]$/.test(name)) return name.charCodeAt(0);
  if (/^D[0-9]$/.test(name)) return name.charCodeAt(1);
  let m = /^NumPad([0-9])$/.exec(name);
  if (m) return 0x60 + Number(m[1]);
  m = /^F([0-9]+)$/.exec(name);
  if (m && Number(m[1]) >= 1 && Number(m[1]) <= 24) return 0x70 + Number(m[1]) - 1;
  throw new Error(`pc-keymap.json: no virtual-key code for "${pcKey}"`);
}

const plain = [];
const alt = [];
const ctrl = [];
for (const k of spec.keys) {
  const mods = k.pcModifiers ?? '';
  const row = { vk: vkOf(k.pcKey), grid: k.position, name: `${mods ? mods + '+' : ''}${k.pcKey}` };
  if (mods === 'Alt') alt.push(row);
  else if (mods === '') plain.push(row);
  else if (mods === 'Ctrl' && (k.positionModifiers ?? '') === '') ctrl.push(row); /* own TDV key */
  else if (mods !== 'Ctrl' || k.positionModifiers !== 'Ctrl')
    throw new Error(`pc-keymap.json: no rule for ${mods}+${k.pcKey} with "${k.positionModifiers}"`);
  /* A Ctrl+ row that keeps the 4580's Ctrl is the plain PC key's row with Ctrl passed through
     (modifierRule); checked below, no row of its own. */
}
for (const k of spec.keys.filter((x) => x.pcModifiers === 'Ctrl' && x.positionModifiers === 'Ctrl')) {
  if (!plain.some((r) => r.vk === vkOf(k.pcKey) && r.grid === k.position))
    throw new Error(`pc-keymap.json: Ctrl+${k.pcKey} is not the plain key's ${k.position} with Ctrl`);
}

const source = `src/shared/spec/tdv2200/pc-keymap.json (${spec.generatedOn ?? 'no date'})`;

function cRows(rows) {
  return rows.map((r) => `    {0x${r.vk.toString(16).toUpperCase().padStart(2, '0')}, "${r.grid}"}, /* ${r.name} */`).join('\n');
}

const c = `/*
 * keys_pc_map.c - the PC key map Ronny decided, written by src/c/tools/gen-pc-keymap.mjs from
 * ${source}. Do not edit: change the spec, run the tool.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "keys_internal.h"

const RtPcKey g_rt_pc_keys[] =
{
${cRows(plain)}
};
const size_t g_rt_pc_key_count = sizeof g_rt_pc_keys / sizeof g_rt_pc_keys[0];

const RtPcKey g_rt_pc_alt_keys[] =
{
${cRows(alt)}
};
const size_t g_rt_pc_alt_key_count = sizeof g_rt_pc_alt_keys / sizeof g_rt_pc_alt_keys[0];

const RtPcKey g_rt_pc_ctrl_keys[] =
{
${cRows(ctrl)}
};
const size_t g_rt_pc_ctrl_key_count = sizeof g_rt_pc_ctrl_keys / sizeof g_rt_pc_ctrl_keys[0];
`;

/* windowsKeyRule of the spec (Ronny, 2026-12-09): LWin = FUNK is only for terminals with no
   operating system under them (the board). The web terminal runs under one: no LWin row there. */
const LWIN = NAMED.LWin;

function tsRows(rows) {
  return rows.filter((r) => r.vk !== LWIN).map((r) => `  [${r.vk}, '${r.grid}'], // ${r.name}`).join('\n');
}

const ts = `/**
 * The PC key map Ronny decided, written by src/c/tools/gen-pc-keymap.mjs from
 * ${source}. Do not edit: change the spec, run the tool.
 * Each row is [virtual-key code, 4580 grid position]; keypad ENTER is 256 + 13.
 */
export const PC_KEYS: ReadonlyArray<readonly [number, string]> = [
${tsRows(plain)}
];

/** The Alt+ keys of the same map. */
export const PC_ALT_KEYS: ReadonlyArray<readonly [number, string]> = [
${tsRows(alt)}
];

/** The Ctrl+ keys of the same map that press a TDV key of their own, without the 4580's Ctrl. */
export const PC_CTRL_KEYS: ReadonlyArray<readonly [number, string]> = [
${tsRows(ctrl)}
];
`;

function mdRows(rows) {
  return rows.map((r) => {
    const k = spec.keys.find((x) => x.position === r.grid && `${x.pcModifiers ? x.pcModifiers + '+' : ''}${x.pcKey}` === r.name);
    return `| ${r.name} | ${r.grid} | ${(k && k.legend) || ''} |`;
  }).join('\n');
}

const md = `# PC keys and the TDV 2200 keyboard

This page is written by \`src/c/tools/gen-pc-keymap.mjs\` from \`src/shared/spec/tdv2200/pc-keymap.json\`
(${spec.generatedOn ?? 'no date'}). Do not edit it: change the spec and run
\`node src/c/tools/gen-pc-keymap.mjs\`.

## What it is

Each row says which key of the TDV 4580 keyboard (its grid position, for example G1) a PC key
presses. Ronny decided the map on 2026-12-07: "RetroCore's map + nd-120's Alt keys".

${spec.modifierRule}

## Who uses it

The same table is used by all programs, so a PC key presses the same TDV key everywhere:

| Program | Where the table is | Read by |
|---|---|---|
| C library (ndtermx on the PC, ndterm on the RP2350pc board) | \`src/c/shared/terminal/keys_pc_map.c\` | \`rt_keys_find_host\`, \`rt_keys_find_alt\`, \`rt_keys_find_ctrl\` in \`src/c/shared/terminal/keys.c\` |
| Web terminal | \`src/web/shared/keyboard/PcKeymap.ts\` | \`TDV2200KeyRegistry.ts\` |

A PC key that is not in the table keeps the TDV key the key table itself names
(\`RtKeyInfo.host\` in \`src/c/shared/terminal/keys_table.c\`, the \`vk\` of \`reg()\` on the web).

Besides the table, Alt+1 to Alt+8 and Alt+F1 to Alt+F8 press the PUSH keys P1 to P8
(G1 to G8).

## Changing the Alt keys

All programs have the same map at start, and all let a user give an Alt key another TDV key
(Ronny, 9 December 2026). The keys that can be changed are Alt with every letter A-Z, and Alt
with Backspace, Delete, PageUp and PageDown; the list is \`src/c/shared/terminal/keymap.c\` in C and
\`src/web/shared/keyboard/AltKeymap.ts\` on the web, and \`src/c/tests/test_keys.c\` checks they are the same.
A setting names the key and the TDV key (grid position or key name), or \`none\`:

    alt.H = G53
    alt.S = none

| Program | Where |
|---|---|
| ndtermx | the settings file, and the Alt keys page of the F12 menu |
| RP2350pc board | the Alt keys page of the F12 menu, kept in flash |
| Web terminal | option \`altKeys: {'alt.H': 'G53'}\` or \`term.setAltKeys(...)\`; the demo page has an "Alt keys" box, kept in the browser |

## Exceptions, decided by Ronny

- **F12 (2026-12-09):** the map gives F12 to SLUTT (G54). ndtermx and the board keep F12 for
  their own menu, so there F12 opens the menu; SLUTT is still on End and on Alt+X. The table
  keeps the row, for programs with no menu of their own.
- **Windows key (2026-12-09):** ${spec.windowsKeyRule} The web table leaves the row out; in the
  C library the row works only after \`rt_keys_set_windows_key(true)\`, which the board calls
  (\`src/c/ndtermx-rp2350pc/usb_keyboard.c\`) and ndtermx does not.

## Plain keys

| PC key | TDV key | Legend |
|---|---|---|
${mdRows(plain)}

## Alt keys

| PC key | TDV key | Legend |
|---|---|---|
${mdRows(alt)}

## Ctrl

${spec.tabRule}

${spec.keys.filter((k) => (k.pcModifiers ?? '') !== '' && k.pcModifiers !== 'Alt').map((k) => `- ${k.pcModifiers}+${k.pcKey} presses ${k.position} (${k.legend ?? ''})`).join('\n')}
`;

const check = process.argv.includes('--check');
let differ = false;
for (const [path, text] of [[join(root, 'src', 'c', 'shared', 'terminal', 'keys_pc_map.c'), c],
                            [join(root, 'src', 'web', 'shared', 'keyboard', 'PcKeymap.ts'), ts],
                            [join(root, 'docs', 'c', 'pc-keymap.md'), md]]) {
  let old = null;
  try { old = readFileSync(path, 'utf8'); } catch { /* not there yet */ }
  if (old === text) continue;
  if (check) { console.error(`differs: ${path}`); differ = true; continue; }
  writeFileSync(path, text);
  console.log(`wrote ${path}`);
}
process.exit(differ ? 1 : 0);
