/**
 * The TDV 2200 cases measured on the TDV 2200/9 S firmware on 22 December 2026 (RetroCore runs
 * U93 and U32, a fresh boot per case; the raw log is
 * docs/spec/TDV1200/ROM/measured-cr-lf-so-csi-x-2026-12-22.txt in the C# RetroTerm repository).
 * The same cases as the C library's src/c/tests/test_crlf.c (measured_*) and src/c/tests/test_tdv.c
 * (CSI n X past the row end). Only state B (Extended Control On) is modelled here; rows and
 * columns count from 0, the log counts from 1.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { TerminalEmulatorBase } from '../../../shared/emulators/TerminalEmulatorBase';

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

/*
 * Measured on the TDV 2200/9 S firmware on 23 December 2026, state B
 * (docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt in the C# RetroTerm repository); the
 * C library's src/c/tests/test_crlf.c (measured_control_after_parameter_state_b,
 * measured_cr_on_row_25) and src/c/tests/test_tdv.c (measured_stx_etx, measured_grm_change,
 * measured_clear_lamps). Page mode (CSI 47 h) and the Clear Lamps set-up (CSI 61 h) are not
 * modelled here.
 */
describe('TDV 2200 measured 23 December 2026 (state B)', () => {
  it.each([
    [false, 'AB\x1b[1\rmA'], [false, 'AB\x1b[1\nmA'], [false, 'AB\x1b[1;\rmA'],
    [true, 'AB\x1b[1\rmA'], [true, 'AB\x1b[1\nmA'], [true, 'AB\x1b[1;\rmA'],
  ])('CR or LF after a parameter inside ESC [ ends the sequence, the final is text (CRLF %s, %j)', (crlf, text) => {
    const { e, sent } = make(crlf);
    put(e, text);
    expect(row(e, 0)).toBe('ABmA');
    expect(row(e, 1)).toBe('');
    expect(cursor(e)).toEqual([0, 4]);
    expect(sent()).toBe('');
  });

  // Measured 24 December 2026 on the 9 S firmware in RetroCore (Tdv2200CrLfAfterIntermediateTests,
  // RetroCore repository; RetroTerm commit d340ff22): after an intermediate byte the same as after a
  // parameter. The C library's measured_control_after_intermediate_state_b in
  // src/c/tests/test_crlf.c.
  it.each([
    ['\x1b[ \r'], ['\x1b[ \n'], ['\x1b[1 \r'], ['\x1b[1 \n'], ['\x1b[!\r'],
  ])('CR or LF after an intermediate inside ESC [ ends the sequence, the next byte is text (%j)', (seq) => {
    const { e, sent } = make(false);
    put(e, 'HELLO' + seq + 'X');
    expect(row(e, 0)).toBe('HELLOX');
    expect(row(e, 1)).toBe('');
    expect(cursor(e)).toEqual([0, 6]);
    expect(sent()).toBe('');
  });

  it.each([true, false])('CR on row 25 with set-up CRLF %s', (crlf) => {
    const { e } = make(crlf);
    put(e, '\x1b[1;1HROW1TEXT\x1b[25;1HROW25XYZ\x1b[25;5HA\r');
    expect(cursor(e)).toEqual([24, 0]);
    put(e, 'B');
    expect(cursor(e)).toEqual([24, 1]);
    if (crlf) {
      expect(row(e, 0)).toBe('');
      expect(row(e, 23)).toBe('ROW2AXYZ');
      expect(row(e, 24)).toBe('B');
    } else {
      expect(row(e, 0)).toBe('ROW1TEXT');
      expect(row(e, 24)).toBe('BOW2AXYZ');
    }
  });

  it('STX puts the video off and keeps the screen and the cursor, ETX puts it on', () => {
    const { e } = make();
    put(e, 'HELLO');
    expect(e.videoOn).toBe(true);
    put(e, '\x02');
    expect(e.videoOn).toBe(false);
    expect(row(e, 0)).toBe('HELLO');
    expect(cursor(e)).toEqual([0, 5]);
    put(e, '\x03');
    expect(e.videoOn).toBe(true);
    expect(row(e, 0)).toBe('HELLO');
    expect(cursor(e)).toEqual([0, 5]);
  });

  it('CSI 62 l erases the screen and puts the cursor home', () => {
    const { e } = make();
    put(e, 'HELLO\x1b[62l');
    for (let r = 0; r < e.height; r++) expect(row(e, r)).toBe('');
    expect(cursor(e)).toEqual([0, 0]);
    put(e, 'X');
    expect(row(e, 0)).toBe('X');
    expect(cursor(e)).toEqual([0, 1]);
  });

  it('SYN puts lamps 1 to 3 out and leaves lamp 4 (Clear Lamps as booted)', () => {
    const { e, sent } = make();
    put(e, '\x1b[1;2;3;4S');
    for (let lamp = 1; lamp <= 4; lamp++) expect(e.messageLEDs.getState(lamp)).toBe(1);
    put(e, '\x16');
    expect(e.messageLEDs.getState(1)).toBe(0);
    expect(e.messageLEDs.getState(2)).toBe(0);
    expect(e.messageLEDs.getState(3)).toBe(0);
    expect(e.messageLEDs.getState(4)).toBe(1);
    expect(sent()).toBe('');
  });
});

describe('TDV 2200 CSI 47 h is Page, CSI 47 l Roll (5F29; measured-open-cases-2026-12-23.txt case 2)', () => {
  // CSI 1;1 H ROW1TEXT, CSI 25;1 H ROW25XYZ, then CSI 25;5 H and 41 0D 42 on row 25
  function rowCase(e: TDV2200Emulator): void {
    put(e, '\x1b[1;1HROW1TEXT\x1b[25;1HROW25XYZ\x1b[25;5HA\rB');
  }

  it('case 2.0: CRLF set-up, Roll as booted: CR on row 25 rolls the page up', () => {
    const { e } = make(true);
    rowCase(e);
    expect(row(e, 0)).toBe('');
    expect(row(e, 23)).toBe('ROW2AXYZ');
    expect(row(e, 24)).toBe('B');
    expect(cursor(e)).toEqual([24, 1]);
  });

  it('case 2.1: CRLF set-up, after CSI 47 h: CR on row 25 does not roll, the cursor stays on row 25', () => {
    const { e } = make(true);
    put(e, '\x1b[47h');
    expect(e.pageMode).toBe(true);
    rowCase(e);
    expect(row(e, 0)).toBe('ROW1TEXT');
    expect(row(e, 23)).toBe('');
    expect(row(e, 24)).toBe('BOW2AXYZ');
    expect(cursor(e)).toEqual([24, 1]);
  });

  it('case 2.2: CR set-up, Roll: CR goes to column 1 and nothing rolls', () => {
    const { e } = make(false);
    rowCase(e);
    expect(row(e, 0)).toBe('ROW1TEXT');
    expect(row(e, 24)).toBe('BOW2AXYZ');
  });

  it('Page: LF on row 25 does not roll and keeps the column (src/c/shared/terminal/tdv2200.c line_feed, 2215 4.2.8)', () => {
    const { e } = make();
    put(e, '\x1b[47h\x1b[1;1HTOP\x1b[25;3HX\n');
    expect(row(e, 0)).toBe('TOP');
    expect(row(e, 24)).toBe('  X');
    expect(cursor(e)).toEqual([24, 3]);
  });

  it('CSI 47 l goes back to Roll: LF on row 25 rolls again', () => {
    const { e } = make();
    put(e, '\x1b[47h\x1b[47l\x1b[1;1HTOP\x1b[25;3HX\n');
    expect(e.pageMode).toBe(false);
    expect(row(e, 0)).toBe('');
    expect(row(e, 23)).toBe('  X');
  });

  it('CSI 47 h is not the alternate screen: the text stays', () => {
    const { e } = make();
    put(e, 'KEEP\x1b[47h');
    expect(e.buffer.isUsingAlternateBuffer).toBe(false);
    expect(row(e, 0)).toBe('KEEP');
  });
});

describe('TDV 2200 Page: no wrap at the end of the bottom row (src/c/shared/terminal/tdv2200.c cursor_right)', () => {
  it('two characters at column 80 of row 25: the second takes the same place, nothing rolls', () => {
    const { e } = make();
    put(e, '\x1b[47h\x1b[1;1HTOP\x1b[25;80HXY');
    expect(row(e, 0)).toBe('TOP');
    expect(e.buffer.getCell(24, 79).getString()).toBe('Y');
    expect(cursor(e)).toEqual([24, 79]);
  });

  it('in Roll with End of Line Wrap (mode 36) on, the same bytes wrap and roll', () => {
    const { e } = make();
    put(e, '\x1b[36h\x1b[1;1HTOP\x1b[25;80HXY');
    expect(row(e, 0)).toBe('');
    expect(row(e, 24)).toBe('Y');
  });
});
