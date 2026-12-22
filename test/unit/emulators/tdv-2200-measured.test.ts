/**
 * The TDV 2200 cases measured on the TDV 2200/9 S firmware on 22 December 2026 (RetroCore runs
 * U93 and U32, a fresh boot per case; the raw log is
 * docs/spec/TDV1200/ROM/measured-cr-lf-so-csi-x-2026-12-22.txt in the C# RetroTerm repository).
 * The same cases as the C library's c/tests/test_crlf.c (measured_*) and c/tests/test_tdv.c
 * (CSI n X past the row end). Only state B (Extended Control On) is modelled here; rows and
 * columns count from 0, the log counts from 1.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../src/emulators/tdv/TDV2200Emulator';
import { TerminalEmulatorBase } from '../../../src/emulators/TerminalEmulatorBase';

function make(crIsCrlf = false): { e: TDV2200Emulator; sent: () => string } {
  const e = new TDV2200Emulator(80, 25);
  e.crIsCrlf = crIsCrlf;
  let out = '';
  e.onDataToSend.on((d) => { out += String.fromCharCode(...d); });
  return { e, sent: () => out };
}
function put(e: TerminalEmulatorBase, text: string): void {
  e.processData(new TextEncoder().encode(text));
}
function row(e: TerminalEmulatorBase, r: number): string {
  let line = '';
  for (let c = 0; c < e.width; c++) line += e.buffer.getCell(r, c).getString();
  return line.trimEnd();
}
function cursor(e: TerminalEmulatorBase): [number, number] {
  return [e.cursor.row, e.cursor.column];
}

describe('TDV 2200 CSI n X runs over the row ends to the end of row 25 (log Q3)', () => {
  function filled(): TDV2200Emulator {
    const { e } = make();
    // rows 1, 23, 24 and 25 (log numbering) full of a, b, c and d, 79 characters each
    put(e, '\x1b[1;1H' + 'a'.repeat(79) + '\x1b[23;1H' + 'b'.repeat(79) +
      '\x1b[24;1H' + 'c'.repeat(79) + '\x1b[25;1H' + 'd'.repeat(79));
    return e;
  }

  it('CSI 25;70 H CSI 20 X erases row 25 from column 70 and stops there, the cursor stays', () => {
    const e = filled();
    put(e, '\x1b[25;70H\x1b[20X');
    expect(cursor(e)).toEqual([24, 69]);
    expect(row(e, 24)).toBe('d'.repeat(69));
    expect(row(e, 0)).toBe('a'.repeat(79));
    expect(row(e, 22)).toBe('b'.repeat(79));
    expect(row(e, 23)).toBe('c'.repeat(79));
  });

  it('CSI 24;70 H CSI 100 X erases row 24 from column 70 and all of row 25, the cursor stays', () => {
    const e = filled();
    put(e, '\x1b[24;70H\x1b[100X');
    expect(cursor(e)).toEqual([23, 69]);
    expect(row(e, 23)).toBe('c'.repeat(69));
    expect(row(e, 24)).toBe('');
    expect(row(e, 0)).toBe('a'.repeat(79));
    expect(row(e, 22)).toBe('b'.repeat(79));
  });

  it('CSI 24;75 H CSI 10 X erases to the end of row 24 and on into the start of row 25', () => {
    const e = filled();
    put(e, '\x1b[24;75H\x1b[10X');
    expect(row(e, 23)).toBe('c'.repeat(74));
    expect(row(e, 24)).toBe('    ' + 'd'.repeat(75));
    expect(cursor(e)).toEqual([23, 74]);
  });
});

describe('TDV 2200 CR and LF (log (b), (c), (d))', () => {
  it('LF keeps the column', () => {
    const { e } = make();
    put(e, 'ABCD\rX\n');
    expect(cursor(e)).toEqual([1, 1]);
  });

  it.each([false, true])('host 41 42 0D 43 with set-up CRLF %s', (crlf) => {
    const { e } = make(crlf);
    put(e, 'AB\rC');
    if (crlf) {
      expect(row(e, 0)).toBe('AB');
      expect(row(e, 1)).toBe('C');
      expect(cursor(e)).toEqual([1, 1]);
    } else {
      expect(row(e, 0)).toBe('CB');
      expect(cursor(e)).toEqual([0, 1]);
    }
  });

  it.each([false, true])('CSI 32 h sets CRLF and CSI 32 l sets CR, nothing sent (set-up CRLF %s)', (crlf) => {
    let m = make(crlf);
    put(m.e, '\x1b[32h');
    expect(cursor(m.e)).toEqual([0, 0]);
    expect(m.sent()).toBe('');
    put(m.e, 'AB\rC');
    expect(row(m.e, 1)).toBe('C');
    expect(cursor(m.e)).toEqual([1, 1]);

    m = make(crlf);
    put(m.e, '\x1b[32l');
    expect(cursor(m.e)).toEqual([0, 0]);
    expect(m.sent()).toBe('');
    put(m.e, 'AB\rC');
    expect(row(m.e, 0)).toBe('CB');
    expect(cursor(m.e)).toEqual([0, 1]);
  });

  it.each([
    [false, '\r'], [false, '\n'], [true, '\r'], [true, '\n'],
  ])('CR or LF straight after ESC [ does not act and ends the sequence (set-up CRLF %s, %j)', (crlf, control) => {
    const { e } = make(crlf);
    put(e, `AB\x1b[${control}1mA`);
    expect(row(e, 0)).toBe('AB1mA');
    expect(row(e, 1)).toBe('');
    expect(cursor(e)).toEqual([0, 5]);
  });

  it('without the control ESC [ 1 m is SGR and only A is shown', () => {
    const { e } = make();
    put(e, 'AB\x1b[1mA');
    expect(row(e, 0)).toBe('ABA');
    expect(cursor(e)).toEqual([0, 3]);
  });
});
