/**
 * TDV 2200 rules that src/shared/spec/tdv2200/host-sequences.json has no case for, from the TDV
 * 2215 manual, whose sections each test names. The measured cases are in tdv-2200-spec.test.ts.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { encode, getRowTextTrimmed } from '../../helpers/test-emulator';

function run(text: string): TDV2200Emulator {
  const e = new TDV2200Emulator(80, 25);
  e.processData(encode(text));
  return e;
}
const wide = (e: TDV2200Emulator, row: number): boolean => e.buffer.getCellRef(row, 0).doubleWidth;

describe('TDV 2200 rules from the 2215 manual', () => {
  it('ESC ^ text ESC \\ shows the text in the last row; CLEAR puts row and cursor back', () => {
    const e = run('\x1b[25;1Hbelow\x1b[3;4H\x1b^secret\x1b\\after');
    expect(getRowTextTrimmed(e.buffer, 24)).toBe('secret');
    expect(getRowTextTrimmed(e.buffer, 2)).toBe(''); // "after" waits
    e.clearKey();
    expect(getRowTextTrimmed(e.buffer, 24)).toBe('below');
    expect(getRowTextTrimmed(e.buffer, 2)).toBe('   after');
  });

  it('mode 7 PRECEDING: IL and DL move the lines above the cursor (2215 8.7.1)', () => {
    const lines = '1\r\n2\r\n3\r\n4\x1b[3;1H\x1b[7h';
    const text = (e: TDV2200Emulator): string[] => [0, 1, 2, 3].map((r) => getRowTextTrimmed(e.buffer, r));
    expect(text(run(`${lines}\x1b[L`))).toEqual(['2', '3', '', '4']);
    expect(text(run(`${lines}\x1b[M`))).toEqual(['', '1', '2', '4']);
  });

  it('ED makes the rows that lie wholly in the erased part single-width (7.8.4)', () => {
    const rows = 'a\x1b#6\r\nb\x1b#6\r\nc\x1b#6'; // the cursor ends in row 3, column 2
    const widths = (text: string): boolean[] => [0, 1, 2].map((r) => wide(run(rows + text), r));
    expect(widths('')).toEqual([true, true, true]);
    expect(widths('\x1b[2J')).toEqual([false, false, false]);
    expect(widths('\x1b[2;2H\x1b[J')).toEqual([true, true, false]); // row 2 only in part
    expect(widths('\x1b[2;2H\x1b[1J')).toEqual([false, true, true]);
    expect(widths('\x1b[2K')).toEqual([true, true, true]); // EL leaves the width
  });

  it('ESC # 6 makes a wide row in Graphic Rendition SGR only (7.8.5)', () => {
    expect(wide(run('a\x1b#6'), 0)).toBe(true);
    expect(wide(run('\x1b[62la\x1b#6'), 0)).toBe(false);
    expect(wide(run('\x1b[62l\x1b[62ha\x1b#6'), 0)).toBe(false); // Underline
  });

  it('SO in Graphic Rendition SGR does not call the set in G1 (4.2.3)', () => {
    expect(run('\x1b)1\x0Ea').buffer.getCellRef(0, 0).fontNumber).toBe(0);
  });
});
