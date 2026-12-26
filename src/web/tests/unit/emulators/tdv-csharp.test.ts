/**
 * The TDV2200 and the parser against TDVEmulatorBase.cs, TDV2200Emulator.cs,
 * TDVRectangleOperations.cs and EscapeSequenceParser.cs of the C# emulator.
 */
import { describe, it, expect } from 'vitest';
import { TerminalEmulatorBase } from '../../../shared/emulators/TerminalEmulatorBase';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { ND1200Emulator } from '../../../shared/emulators/tdv/ND1200Emulator';
import { CharacterAttributes } from '../../../shared/buffer/CharacterAttributes';

function run<T extends TerminalEmulatorBase>(text: string, emulator: T): T {
  emulator.processData(new TextEncoder().encode(text));
  return emulator;
}
/** The rectangle and work area commands are the ND-1200 type's. */
function tdv(text: string): ND1200Emulator {
  return run(text, new ND1200Emulator(10, 6));
}
function rows(e: TerminalEmulatorBase): string {
  const lines: string[] = [];
  for (let r = 0; r < e.height; r++) {
    let line = '';
    for (let c = 0; c < e.width; c++) line += e.buffer.getCell(r, c).getString();
    lines.push(line.trimEnd());
  }
  return lines.join('|');
}
/** The cells with an attribute, as row and column digits. */
function marked(e: TerminalEmulatorBase, attribute: CharacterAttributes): string {
  const cells: string[] = [];
  for (let r = 0; r < e.height; r++) {
    for (let c = 0; c < e.width; c++) {
      if (e.buffer.getCell(r, c).attributes & attribute) cells.push(`${r}${c}`);
    }
  }
  return cells.join(' ');
}
const six = '\x1b[1;1Ha\x1b[2;1Hb\x1b[3;1Hc\x1b[4;1Hd\x1b[5;1He\x1b[6;1Hf';

describe('CAN and SUB', () => {
  it.each([
    ['\x1b[\x18D', 'abcD'], ['\x1b[\x1aD', 'abcD'], ['\x1b\x18D', 'abcD'], ['\x1b[2\x1aD', 'abcD'],
    ['\x1b[2 \x18D', 'abcD'], ['\x1b#\x1a8', 'abc8'], ['\x1b]0;t\x18D', 'abcD'],
    ['\x1bPq1\x1aD', 'abcD'],
  ])('%j cancels the sequence', (text, want) => {
    const e = run('abc' + text, new TerminalEmulatorBase(10, 6));
    expect(rows(e)).toBe(want + '|||||');
  });
});

describe('rectangles', () => {
  const R = CharacterAttributes.Reverse;
  const U = CharacterAttributes.Underline;

  it('NDSAR takes the corners first, counted from 1, and replaces the rendition', () => {
    const e = tdv('\x1b[4mabcdef\x1b[1;2;2;3;7z');
    expect(marked(e, R)).toBe('01 02 11 12');
    expect(marked(e, U)).toBe('00 03 04 05');
    expect(marked(tdv('\x1b[4mabc\x1b[1;1;1;2z'), U)).toBe('02');
  });

  it('NDAAR adds several attributes', () => {
    const e = tdv('\x1b[4mab\x1b[1;1;1;1;7;5{');
    expect([marked(e, R), marked(e, U), marked(e, CharacterAttributes.Blink)]).toEqual(['00', '00 01', '00']);
  });

  it('NDRAR is | and removes', () => {
    expect(marked(tdv('\x1b[4;7mab\x1b[1;1;1;1;7|'), R)).toBe('01');
  });

  it('NDFC is } and fills; a space by default; a string draws nothing', () => {
    expect(rows(tdv('\x1b[2;2;3;4;88}'))).toBe('| XXX| XXX|||');
    expect(rows(tdv('abcd\x1b[1;2;1;3}'))).toBe('a  d|||||');
    expect(rows(tdv('abcd\x1b[1;2;1;3;88;89}'))).toBe('abcd|||||');
  });

  it('ignores wrong corners and one to three parameters', () => {
    expect(marked(tdv('\x1b[2;2;1;1;7z\x1b[1;1;1z'), R)).toBe('');
  });

  it('without parameters uses the work area', () => {
    expect(rows(tdv('abcd\x1b[1;2;1;3~\x1b[}'))).toBe('a  d|||||');
  });

  it('NDDWA, NDSREC and NDRREC take line and column from 1', () => {
    expect(tdv('\x1b[2;3;4;5~').currentWorkArea).toEqual({ left: 2, top: 1, right: 4, bottom: 3 });
    expect(tdv('\x1b[4;3;2;5~').workAreas.hasWorkArea).toBe(false);
    expect(tdv('\x1b[2;3;4;5~\x1b[1;1~').workAreas.hasWorkArea).toBe(true);
    expect(rows(tdv('abc\x1b[1;2;1;3u\x1b[3;4v'))).toBe('abc||   bc|||');
  });
});

describe('p and q', () => {
  it('with an intermediate byte are not NDLIWA and NDDLWA', () => {
    expect(rows(tdv(six + '\x1b[2;1H\x1b[1 q\x1b[1"q\x1b[0"q\x1b[1"p'))).toBe('a|b|c|d|e|f');
  });

  it('count the line from the top of the work area, not from the cursor (ND-1200 5.40, 5.45)', () => {
    expect(rows(tdv(six + '\x1b[2;1;4;10~\x1b[6;1H\x1b[p'))).toBe('a||b|c|e|f');
    expect(rows(tdv(six + '\x1b[2;1;4;10~\x1b[6;1H\x1b[1;2q'))).toBe('a|b|d||e|f');
    expect(rows(tdv(six + '\x1b[2;1;4;10~\x1b[1;4q'))).toBe('a|b|c|d|e|f'); // no line 4 there
  });
});
