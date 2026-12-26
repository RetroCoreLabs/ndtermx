/**
 * The ND-1200 type (ND1200Emulator): what it has that the TDV 2200/9 S drops. Sources: the ND-1200
 * manual ND-12054-1, and src/c/shared/terminal/tdv_rect.c and tdv2200.c, which cite its sections.
 * The TDV 2200 half of each pair is in tdv-2200-spec.test.ts, measured.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { ND1200Emulator } from '../../../shared/emulators/tdv/ND1200Emulator';
import { encode, collectResponses, decodeResponse, getRowTextTrimmed } from '../../helpers/test-emulator';

function both(text: string): { nd: TDV2200Emulator; tdv: TDV2200Emulator } {
  const nd = new ND1200Emulator(80, 25);
  const tdv = new TDV2200Emulator(80, 25);
  for (const e of [nd, tdv]) e.processData(encode(text));
  return { nd, tdv };
}
const at = (e: TDV2200Emulator): number[] => [e.cursor.row, e.cursor.column];

describe('ND-1200 type', () => {
  it('has its own name', () => {
    expect(new ND1200Emulator(80, 25).getTerminalType()).toBe('ND1200');
  });

  it('answers CSI c, which the TDV 2200 does not', () => {
    const nd = new ND1200Emulator(80, 25);
    const responses = collectResponses(nd);
    nd.processData(encode('\x1b[c'));
    expect(responses.map(decodeResponse)).toEqual(['\x1b[?220;0c']);
  });

  it.each([
    ['CSI f', '\x1b[5;6f', [4, 5]], ['CSI d', '\x1b[5d', [4, 0]], ['CSI G', '\x1b[6G', [0, 5]],
    ['CSI E', '\x1b[2E', [2, 0]],
  ])('%s moves the cursor there and nowhere on the TDV 2200', (_name, text, want) => {
    const { nd, tdv } = both(text);
    expect(at(nd)).toEqual(want);
    expect(at(tdv)).toEqual([0, 0]);
  });

  it('CSI n SP @ and CSI n SP A move the columns', () => {
    const left = both('ABCDEF\x1b[2 @');
    expect(getRowTextTrimmed(left.nd.buffer, 0)).toBe('CDEF');
    expect(getRowTextTrimmed(left.tdv.buffer, 0)).toBe('ABCDEF');
    expect(getRowTextTrimmed(both('ABCDEF\x1b[2 A').nd.buffer, 0)).toBe('  ABCDEF');
  });

  it('with Origin Mode the cursor counts from the work area and stays in it (5.41)', () => {
    const area = '\x1b[5;11;10;20~\x1b[?6h'; // lines 5 to 10, columns 11 to 20
    expect(at(both(`${area}\x1b[2;3H`).nd)).toEqual([5, 12]);
    expect(at(both(`${area}\x1b[2;3H\x1b[50B`).nd)).toEqual([9, 12]);
    expect(at(both(`${area}\x1b[2;3H\x1b[7;1H`).nd)).toEqual([5, 12]); // off the area: ignored
  });

  it('RI on the first line in Page mode does nothing (5.62)', () => {
    expect(getRowTextTrimmed(both('TOP\x1b[47h\x1bM').nd.buffer, 0)).toBe('TOP');
    expect(getRowTextTrimmed(both('TOP\x1bM').nd.buffer, 1)).toBe('TOP');
  });

  it('CSI U sets no national letters, it is the 9 S\'s own', () => {
    const { nd, tdv } = both('');
    expect(nd.currentISO646Variant).toBe(tdv.currentISO646Variant);
  });
});
