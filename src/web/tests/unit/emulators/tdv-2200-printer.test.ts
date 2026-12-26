/**
 * Printing on the TDV 2200/9 S: CSI i and CSI 0 i print the screen (U93 3526 -> U32 9923), CSI 5 i
 * relays the host bytes to the printer until ESC [ 4 i, the Printer Form-feed set-up (mode 72)
 * sends a form feed before and/or after, and Printer Mode Log (mode 69 twice) prints the cursor's
 * row before LF and FF and ignores every CSI i. A printer that takes nothing (none set, or one
 * that answers false) holds the host bytes until the CLEAR key (U32 99C6). The same cases as the
 * C library's src/c/tests/test_tdv.c (print_screen, print_screen_bytes, mode_72_printer_form_feed,
 * mode_69_printer_log, national_set_printed, printer_relay); the rules are print_command,
 * print_row, printed_byte, printer_byte, log_row and rt_tdv_relay_byte in
 * src/c/shared/terminal/tdv2200.c.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { TDV2215Emulator } from '../../../shared/emulators/tdv/TDV2215Emulator';

function put(e: { processData(data: Uint8Array): void }, text: string): void {
  const bytes = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) bytes[i] = text.charCodeAt(i);
  e.processData(bytes);
}

/** A terminal with a printer that takes everything, and what it printed as text. */
function printed(text: string): string {
  const e = new TDV2200Emulator(80, 25);
  let paper = '';
  e.printer = (data) => {
    for (let i = 0; i < data.length; i++) paper += String.fromCharCode(data[i]);
    return true;
  };
  put(e, text);
  return paper;
}

/** The bytes printed for a screen whose row 1 is first and every other row is empty. */
function paper(before: string, first: string, after: string): string {
  return before + '\r' + first + '\r\n'.repeat(25) + after;
}

function cellText(e: TDV2200Emulator, row: number, col: number): number {
  return e.buffer.getCellRef(row, col).codepoint;
}

describe('TDV 2200 print screen, CSI i', () => {
  it('with no printer the terminal waits, and the CLEAR key lets the host bytes in again', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, 'AB\x1b[i*');
    expect(cellText(e, 0, 2)).not.toBe(0x2A); // the * waits
    e.clearKey();
    expect(cellText(e, 0, 2)).toBe(0x2A);
  });

  it('a printer that answers false is a printer that takes nothing', () => {
    const e = new TDV2200Emulator(80, 25);
    e.printer = () => false;
    put(e, 'AB\x1b[i*');
    expect(cellText(e, 0, 2)).not.toBe(0x2A);
    e.clearKey();
    expect(cellText(e, 0, 2)).toBe(0x2A);
  });

  it('sends CR, then every row with CR LF; blanks only before a printed character', () => {
    expect(printed('AB  C\x1b[H\x1b[i')).toBe(paper('', 'AB  C', ''));
    expect(printed('AB  C\x1b[H\x1b[0i')).toBe(paper('', 'AB  C', ''));
  });

  it('an attribute mark (SO Y SI in Graphic Rendition Attr., stored 14/0F) prints as a blank', () => {
    // src/c/tests/test_tdv.c print_screen_bytes, with Attr. set by CSI 62 l instead of the set-up;
    // the cleared cells between A and B (stored 00) are blanks too
    expect(printed('\x1b[62lA\x0eY\x0fB\x1b[1;6HC\x1b[i')).toBe(paper('', 'A B  C', ''));
  });

  it('a national position goes through the printer table 9A16 (Norwegian [ stored 02, printed 5B)', () => {
    expect(printed('\x1b%N[x]\x1b[i')).toBe(paper('', '[x]', ''));
  });

  it('CSI n U picks the national column the printer table is read by', () => {
    expect(printed('\x1b[3U[\x1b[i')).toBe(paper('', '[', ''));
    expect(printed('\x1b[12U\\\x1b[i')).toBe(paper('', '\\', ''));
  });

  it('CSI 4 i outside a relay prints nothing', () => {
    expect(printed('A\x1b[4i')).toBe('');
  });
});

describe('TDV 2200 Printer Form-feed set-up, CSI 72 h and l', () => {
  const steps = [
    'first\x1b[72h\x1b[i',
    'first\x1b[72h\x1b[72h\x1b[i',
    'first\x1b[72h\x1b[72h\x1b[72h\x1b[i',
    'first\x1b[72h\x1b[72h\x1b[72h\x1b[72h\x1b[i',
    'first\x1b[72h\x1b[72h\x1b[72l\x1b[i',
  ];
  const before = ['\f', '', '\f', '\f', ''];
  const after = ['', '\f', '\f', '\f', ''];
  for (let i = 0; i < steps.length; i++) {
    it(`step ${i}: None, Before, After, Both, and RM back to None`, () => {
      expect(printed(steps[i])).toBe(paper(before[i], 'first', after[i]));
    });
  }
});

describe('TDV 2200 Printer Mode Log, CSI 69 h twice', () => {
  it('prints the row before LF and FF, and ignores CSI i and CSI 5 i', () => {
    expect(printed('\x1b[69h\x1b[69hfirst\r\nsecond\x1b[i\x1b[5iZ\x0c')).toBe('first\r\nsecondZ\r\n');
  });

  it('Remote (one step) and Local/Rem. (RM) print nothing line by line', () => {
    expect(printed('\x1b[69hfirst\r\n')).toBe('');
    expect(printed('\x1b[69h\x1b[69h\x1b[69lfirst\r\n')).toBe('');
  });
});

describe('TDV 2200 printer relay, CSI 5 i to ESC [ 4 i', () => {
  it('every host byte goes to the printer and none to the screen; ESC [ 4 i is not printed', () => {
    const e = new TDV2200Emulator(80, 25);
    let got = '';
    e.printer = (data) => {
      for (let i = 0; i < data.length; i++) got += String.fromCharCode(data[i]);
      return true;
    };
    put(e, '\x1b[5iAB\x1b[1;5H\x1b[x\x1b[4iC');
    expect(got).toBe('AB\x1b[1;5H\x1b[x');
    expect(cellText(e, 0, 0)).toBe(0x43);
    expect(cellText(e, 0, 1)).toBe(0x20);
    expect(cellText(e, 0, 4)).toBe(0x20);
  });
});

describe('only the TDV 2200 prints', () => {
  it('the TDV 2215 has no printer: CSI i does not stop the host bytes', () => {
    const e = new TDV2215Emulator(80, 25);
    put(e, 'AB\x1b[i*');
    expect(e.buffer.getCellRef(0, 2).codepoint).toBe(0x2A);
    expect('printer' in e).toBe(false);
  });
});
