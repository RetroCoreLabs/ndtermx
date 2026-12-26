/**
 * Graphic Rendition Mode Attr. (state A, mode 62 RM) and Underline (mode 62 once SM) on the
 * TDV 2200, as the C library does them: the same cases as src/c/tests/test_tdv.c (attribute_mode,
 * underline_mode, measured_so_block) and the rules of rt_tdv_attribute, attribute_bytes,
 * write_attrs and shift_code in src/c/shared/terminal/tdv2200.c, rt_tdv_refresh_fields, erase_span,
 * shift_end and edit_lines in src/c/shared/terminal/tdv_edit.c, rt_tdv_sgr in
 * src/c/shared/terminal/tdv_modes.c and the bit-7 rule in src/c/shared/terminal/parser.c.
 *
 * - Between SO and SI every byte 20h-7Eh writes an attribute mark: a blank cell whose rendition
 *   is chosen by the top three bits of the byte (2215 figure 4.1; 9 S firmware U93 25F2), and the
 *   cursor moves on. Control characters still work there, ESC is ignored (2215 4.2.3).
 * - Every cell takes the rendition of the last mark before it, over the row ends.
 * - The marks are stored 10h + code, attribute byte 0Fh: Y 14, B 11, A0h 12, E1h 1F (measured,
 *   src/shared/spec/tdv2200/host-sequences.json A-so-y-si, A-so-si, A-high-*; the measured state-A
 *   SO block of measured-cr-lf-so-csi-x-2026-12-22.txt, Q2, in the C# RetroTerm repository).
 * - In state A a byte from 80h up loses bit 7, and 20h-7Eh then write a mark (A-high-*).
 * - CSI m is not carried out in Attr. or Underline (rt_tdv_sgr: "SGR switched off").
 * - EL, ED and ECH stop at the first mark; ICH and DCH shift only up to the place before a mark;
 *   IL and DL do nothing on a row with a mark and stop at the next row with one.
 * - Underline: SO to SI gives the rendition of the UR switch (mode 56), 2215 8.7.1 note 3.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { CharacterAttributes } from '../../../shared/buffer/CharacterAttributes';

const SHOWN = CharacterAttributes.Dim | CharacterAttributes.Blink | CharacterAttributes.Reverse
  | CharacterAttributes.Underline | CharacterAttributes.Hidden;

function put(e: TDV2200Emulator, text: string): void {
  const bytes = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) bytes[i] = text.charCodeAt(i);
  e.processData(bytes);
}

/** The character and the rendition of one cell, rows and columns from 0, as CHECK_CELL. */
function checkCell(e: TDV2200Emulator, row: number, col: number, char: string, attrs: number): void {
  const cell = e.buffer.getCellRef(row, col);
  expect(String.fromCharCode(cell.codepoint === 0 ? 0x20 : cell.codepoint), `char at ${row},${col}`).toBe(char);
  expect(cell.attributes & SHOWN, `rendition at ${row},${col}`).toBe(attrs);
}

/** Row text with the blanks at the end taken off, as CHECK_ROW. */
function rowText(e: TDV2200Emulator, row: number): string {
  let text = '';
  for (let col = 0; col < e.width; col++) {
    const cp = e.buffer.getCellRef(row, col).codepoint;
    text += String.fromCharCode(cp === 0 ? 0x20 : cp);
  }
  return text.replace(/ +$/, '');
}

describe('TDV 2200 Graphic Rendition Attr.: attribute marks', () => {
  it('2215 4.2.3, figure 4.1 and 7.6.2: marks, their fields, and the edits (C attribute_mode)', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, '\x1b[62l\x1b[1;1HA\x0eA\x0fBC\x1b[3;1H\x0eq\x0f');
    checkCell(e, 0, 0, 'A', 0);
    checkCell(e, 0, 1, ' ', CharacterAttributes.Reverse);
    checkCell(e, 0, 2, 'B', CharacterAttributes.Reverse);
    checkCell(e, 1, 79, ' ', CharacterAttributes.Reverse);
    checkCell(e, 2, 0, ' ', 0);
    expect([e.cursor.row, e.cursor.column]).toEqual([2, 1]);
    put(e, '\x1b[1;1H\x1b[K');
    expect(rowText(e, 0)).toBe('  BC');
    checkCell(e, 0, 2, 'B', CharacterAttributes.Reverse);
    put(e, '\x1b[L\x1b[M');
    checkCell(e, 0, 2, 'B', CharacterAttributes.Reverse);
    put(e, '\x1b[1;2HX');
    checkCell(e, 0, 2, 'B', 0);
    // The C case uses GS (home) between the marks; this emulator takes GS as home only in 2115
    // compatibility (TDV2115CompatibilityHandler), so SI and CUP take its place here.
    put(e, '\x0e\x0f\x1b[1;1H\x0ea\x0f\x1b[1;1H\x0eQ\x1b\x0f');
    checkCell(e, 0, 0, ' ', CharacterAttributes.Underline);
  });

  it('measured, state A: SO A B C D SI E writes four marks stored 11/0F, then E reversed (C measured_so_block)', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, '\x1b[62l\x1b[H');
    put(e, '\x0e');
    expect([e.cursor.row, e.cursor.column]).toEqual([0, 0]);
    put(e, 'ABCD');
    expect([e.cursor.row, e.cursor.column]).toEqual([0, 4]);
    put(e, '\x0f');
    expect([e.cursor.row, e.cursor.column]).toEqual([0, 4]);
    put(e, 'E');
    expect([e.cursor.row, e.cursor.column]).toEqual([0, 5]);
    for (let col = 0; col < 4; col++) {
      const cell = e.buffer.getCellRef(0, col);
      expect(cell.tdvStored & 0xFF, 'mark stored').toBe(0x11);
      expect(e.isAttributeMark(0, col), 'an attribute mark').toBe(true);
    }
    expect(e.buffer.getCellRef(0, 4).tdvStored & 0xFF).toBe(0x45);
    expect(e.isAttributeMark(0, 4)).toBe(false);
    checkCell(e, 0, 4, 'E', CharacterAttributes.Reverse);
    checkCell(e, 0, 5, ' ', CharacterAttributes.Reverse);
    checkCell(e, 24, 79, ' ', CharacterAttributes.Reverse);
  });

  it('measured, state A: a byte from 80h up writes a mark by its low seven bits (A-high-A0, A-high-C1)', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, '\x1b[62l\x1b[H\xA0\xC1');
    expect(e.buffer.getCellRef(0, 0).tdvStored & 0xFF).toBe(0x12);
    expect(e.buffer.getCellRef(0, 1).tdvStored & 0xFF).toBe(0x11);
    expect(e.isAttributeMark(0, 0)).toBe(true);
    expect(e.isAttributeMark(0, 1)).toBe(true);
    expect([e.cursor.row, e.cursor.column]).toEqual([0, 2]);
  });

  it('CSI m is not carried out in state A', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, '\x1b[62l\x1b[H\x1b[7mE');
    checkCell(e, 0, 0, 'E', 0);
  });

  it('ICH and DCH move the cells only up to the place before a mark', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, '\x1b[62l\x1b[HABC\x0ep\x0fZ\x1b[1;1H\x1b[@');
    expect(rowText(e, 0)).toBe(' AB Z');
    put(e, '\x1b[1;1H\x1b[2P');
    expect(rowText(e, 0)).toBe('B   Z');
  });

  it('a change of Graphic Rendition Mode ends SO: from Underline with SO to Attr., A is a character', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, '\x1b[62l\x1b[62h\x0e\x1b[62lA');
    expect(e.isAttributeMark(0, 0)).toBe(false);
    expect(rowText(e, 0)).toBe('A');
  });
});

describe('TDV 2200 Graphic Rendition Underline (C underline_mode)', () => {
  it('2215 4.2.3 and 4.2.4: SO and SI underline, UR picks the rendition', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, 'lost\x1b[62l\x1b[62h\x1b[1;1HA\x0eB\x0fC');
    expect(rowText(e, 0)).toBe('ABC');
    checkCell(e, 0, 0, 'A', 0);
    checkCell(e, 0, 1, 'B', CharacterAttributes.Underline);
    checkCell(e, 0, 2, 'C', 0);
    put(e, '\x1b[56;56h\x0eD\x0f');
    checkCell(e, 0, 3, 'D', CharacterAttributes.Reverse);
    put(e, '\x1b[7mE');
    checkCell(e, 0, 4, 'E', 0);
  });
});
