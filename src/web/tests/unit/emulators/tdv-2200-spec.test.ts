/**
 * The TDV 2200 emulator against src/shared/spec/tdv2200/host-sequences.json: 653 cases of bytes
 * from the host, measured by running the TDV 2200/9 S ROM program
 * (src/shared/spec/tdv2200/README.md). The same comparison as run_host_case in
 * src/c/tests/test_tdv_spec.c: the cells that changed, as the terminal stores them, the cursor, and
 * the bytes sent back.
 *
 * A case that does not match fails by its id. The few that differ on purpose are in DIFFERS, each
 * with its reason, and each of them must still differ: one that passes fails the test, so the list
 * cannot go stale.
 */
import { readFileSync } from 'node:fs';
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { TerminalCell } from '../../../shared/buffer/TerminalCell';
import { CharacterAttributes } from '../../../shared/buffer/CharacterAttributes';

interface SpecCell { row: number; col: number; char: string; attr: string }
interface SpecCase {
  id: string; state: 'A' | 'B'; name: string; hostBytes: string;
  expected: {
    cells: SpecCell[];
    cursor: { row: number; col: number; shown: boolean };
    terminalSent: string;
  };
}

const SPEC = JSON.parse(readFileSync(
  new URL('../../../../shared/spec/tdv2200/host-sequences.json', import.meta.url), 'utf8')) as { cases: SpecCase[] };

const NO_BOARD = 'US: the measured terminal has the graphics board and gives it every byte after US;'
  + ' the web version has no graphics board, and without it US is ignored';
const DIFFERS: Record<string, string> = {
  'B-esc-23-36': 'ESC # 6: the terminal stores a wide row as character, space over 80 cells; here it is'
    + ' 40 cells and a wide-row flag, which looks the same (decided 12 December 2026, as the C library)',
  'A-c0-top-1F': NO_BOARD, 'A-c0-mid-1F': NO_BOARD, 'B-c0-top-1F': NO_BOARD, 'B-c0-mid-1F': NO_BOARD,
};

const hex = (n: number): string => n.toString(16).toUpperCase().padStart(2, '0');
const bytesOf = (text: string): Uint8Array =>
  Uint8Array.from(text.split(' ').filter(Boolean).map((b) => parseInt(b, 16)));

/** The low four bits of the attribute byte (README.md): F invisible, E a wide row, 1 2 4 8. */
function attributeBits(cell: TerminalCell): number {
  const a = cell.attributes;
  if (a & CharacterAttributes.Hidden) return 0x0F;
  if (cell.doubleWidth) return 0x0E;
  return (a & CharacterAttributes.Reverse ? 1 : 0) | (a & CharacterAttributes.Dim ? 2 : 0)
    | (a & CharacterAttributes.Underline ? 4 : 0) | (a & CharacterAttributes.Blink ? 8 : 0);
}

/** A cell as the terminal stores it, "char/attr"; a cell never written since it was cleared 00/00. */
function stored(cell: TerminalCell): string {
  if (cell.fieldAttribute !== 0) return `${hex(cell.tdvStored & 0xFF)}/0F`; // writeMark
  if (cell.tdvStored < 0) return `00/${hex(attributeBits(cell))}`;
  return `${hex(cell.tdvStored & 0xFF)}/${hex(((cell.tdvStored >>> 8) << 6) | attributeBits(cell))}`;
}

function run(c: SpecCase): { got: string[]; want: string[] } {
  const e = new TDV2200Emulator(80, 25);
  e.processData(bytesOf('1B 25 4E')); // ESC % N: both states have Nationality Norwegian
  if (c.state === 'A') e.setExtendedControl(false);
  e.processData(Uint8Array.of(0x19)); // EM, as each measured case starts
  let sent: number[] = [];
  e.onDataToSend.on((data) => { sent.push(...data); });
  const before: string[] = [];
  for (let i = 0; i < 2000; i++) before.push(stored(e.buffer.getCellRef(Math.floor(i / 80), i % 80)));
  sent = [];
  e.processData(bytesOf(c.hostBytes));

  const got: string[] = [];
  for (let i = 0; i < 2000; i++) {
    const now = stored(e.buffer.getCellRef(Math.floor(i / 80), i % 80));
    if (now !== before[i]) got.push(`${Math.floor(i / 80)},${i % 80} ${now}`);
  }
  const want = [...c.expected.cells]
    .sort((x, y) => (x.row * 80 + x.col) - (y.row * 80 + y.col))
    .map((x) => `${x.row},${x.col} ${x.char}/${x.attr}`);
  const q = c.expected.cursor;
  got.push(`cursor ${e.cursor.row},${e.cursor.column} ${e.cursor.visible}`, `sent ${sent.map(hex).join(' ')}`);
  want.push(`cursor ${q.row},${q.col} ${q.shown}`, `sent ${c.expected.terminalSent}`);
  return { got, want };
}

describe('TDV 2200 against the measured cases (src/shared/spec/tdv2200/host-sequences.json)', () => {
  it('has the cases', () => { expect(SPEC.cases.length).toBe(653); });

  it.each(SPEC.cases.map((c) => [c.id, c] as const))('%s', (id, c) => {
    const { got, want } = run(c);
    if (DIFFERS[id] !== undefined) expect(got, `${id} passes now: take it off DIFFERS`).not.toEqual(want);
    else expect(got, c.name).toEqual(want);
  });
});
