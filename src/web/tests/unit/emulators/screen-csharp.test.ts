/**
 * The screen against TerminalEmulatorBase.cs, TerminalBuffer.cs and TerminalProfile.cs of the C#
 * emulator.
 */
import { describe, it, expect } from 'vitest';
import { TerminalEmulatorBase } from '../../../shared/emulators/TerminalEmulatorBase';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { ND1200Emulator } from '../../../shared/emulators/tdv/ND1200Emulator';
import { TerminalBuffer } from '../../../shared/buffer/TerminalBuffer';
import { CharacterAttributes } from '../../../shared/buffer/CharacterAttributes';

function run(text: string, emulator = new TerminalEmulatorBase(10, 6)): TerminalEmulatorBase {
  emulator.processData(new TextEncoder().encode(text));
  return emulator;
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
function sent(text: string): string {
  const e = new TerminalEmulatorBase(10, 6);
  let out = '';
  e.onDataToSend.on((d) => { out += String.fromCharCode(...d); });
  run(text, e);
  return out;
}
const six = '\x1b[1;1Ha\x1b[2;1Hb\x1b[3;1Hc\x1b[4;1Hd\x1b[5;1He\x1b[6;1Hf';

describe('TerminalBuffer', () => {
  it('inserts and deletes on the bottom line', () => {
    expect(rows(run(six + '\x1b[6;1H\x1b[L'))).toBe('a|b|c|d|e|');
    expect(rows(run(six + '\x1b[6;1H\x1b[M'))).toBe('a|b|c|d|e|');
  });

  it('deleting a line at the top adds nothing to the scrollback', () => {
    const e = run(six + '\x1b[1;1H\x1b[M');
    expect(rows(e)).toBe('b|c|d|e|f|');
    expect(e.buffer.scrollbackLineCount).toBe(0);
  });

  it('erasing a line clears the size and font flags', () => {
    const buffer = new TerminalBuffer(4, 2);
    const cell = buffer.getCellRef(0, 1);
    cell.doubleWidth = true;
    cell.doubleHeight = true;
    cell.fontNumber = 5;
    buffer.clearLine(0);
    expect([cell.doubleWidth, cell.doubleHeight, cell.fontNumber]).toEqual([false, false, 0]);
  });
});

describe('line feed and new-line mode', () => {
  it('CR is only a CR in new-line mode, and LF goes to the first column', () => {
    const e = run('\x1b[20hab\rc');
    expect(rows(e)).toBe('cb|||||');
    expect(rows(run('\nde', e))).toBe('cb|de||||');
  });

  it('LF below the scroll region moves down without scrolling', () => {
    expect(rows(run(six + '\x1b[2;4r\x1b[5;1H\nX'))).toBe('a|b|c|d|e|X');
  });
});

describe('margins and origin mode', () => {
  it.each([
    ['\x1b[2;4r\x1b[3;1H\x1b[9A', 1], ['\x1b[2;4r\x1b[3;1H\x1b[9B', 3],
    ['\x1b[2;4r\x1b[1;1H\x1b[9A', 0], ['\x1b[2;4r\x1b[5;1H\x1b[9B', 5],
    ['\x1b[2;4r\x1b[3;1H\x1b[9F', 1], ['\x1b[2;4r\x1b[3;1H\x1b[9E', 3],
    ['\x1b[2;4r\x1b[?6h', 1], ['\x1b[2;4r\x1b[?6h\x1b[9;1H', 3],
    ['\x1b[2;4r\x1b[?6h\x1b[2d', 2], ['\x1b[2;4r\x1b[?6h\x1b[9d', 3],
    ['\x1b[0;4r\x1b[2;1H\x1b[9B', 3], ['\x1b[3;99r\x1b[4;1H\x1b[9A', 2],
  ])('%j ends on row %i', (text, row) => {
    expect(run(text).cursor.row).toBe(row);
  });

  it('CPR counts from the top margin in origin mode', () => {
    expect(sent('\x1b[2;4r\x1b[?6h\x1b[2;3H\x1b[6n')).toBe('\x1b[2;3R');
  });

  it('insert and delete line stay inside the scroll region', () => {
    expect(rows(run(six + '\x1b[2;4r\x1b[3;1H\x1b[L'))).toBe('a|b||c|e|f');
    expect(rows(run(six + '\x1b[2;4r\x1b[3;1H\x1b[M'))).toBe('a|b|d||e|f');
    expect(rows(run(six + '\x1b[2;4r\x1b[1;1H\x1b[L'))).toBe('a|b|c|d|e|f');
    expect(rows(run(six + '\x1b[2;4r\x1b[5;1H\x1b[M'))).toBe('a|b|c|d|e|f');
    expect(run('\x1b[3;5H\x1b[L').cursor.column).toBe(0);
    expect(run('\x1b[3;5H\x1b[M').cursor.column).toBe(0);
  });

  it.each([
    ['base', () => new TerminalEmulatorBase(10, 6)],
    ['ND1200', () => new ND1200Emulator(10, 6)],
  ])('%s: a wrap below the scroll region does not scroll it', (_name, create) => {
    // CSI 36 h: End of Line Wrap, off by default on the TDV; a VT100 has no such mode
    const e = run(six + '\x1b[36h\x1b[2;4r\x1b[6;10HXY', create());
    expect(rows(e)).toBe('a|b|c|d|e|Y        X');
  });
});

describe('DECSC and DECRC', () => {
  it('keep rendition, character sets, origin mode and auto wrap', () => {
    const e = run('\x1b[2;4r\x1b[?6h\x1b[?7l\x1b[1;31;44m\x1b)0\x0e\x1b7'
      + '\x1b[?6l\x1b[?7h\x1b[0m\x1b)B\x0f\x1b8');
    expect(e.currentAttributes).toBe(CharacterAttributes.Bold);
    expect(e.currentForeground.isDefault).toBe(false);
    expect(e.currentBackground.isDefault).toBe(false);
    expect([e.characterSets[1], e.activeCharacterSet]).toEqual([2, 1]);
    expect([e.originMode, e.autoWrapMode, e.cursor.autoWrap]).toEqual([true, false, false]);
  });

  it('DECRC with nothing saved gives home and the normal rendition', () => {
    const e = run('\x1b[3;3H\x1b[1m\x1b8');
    expect([e.cursor.row, e.cursor.column, e.currentAttributes]).toEqual([0, 0, 0]);
  });
});

describe('answers of a VT100', () => {
  it.each([
    ['\x1b[c', '\x1b[?1;2c'], ['\x1b[0c', '\x1b[?1;2c'], ['\x1bZ', '\x1b[?1;2c'],
    ['\x1b[>c', '\x1b[>0;10;0c'], ['\x1b[5c', ''],
  ])('%j', (text, answer) => {
    expect(sent(text)).toBe(answer);
  });
});

describe('VT100 line sizes', () => {
  const size = CharacterAttributes.DoubleWidth | CharacterAttributes.DoubleHeightTop
    | CharacterAttributes.DoubleHeightBottom;
  it.each([
    ['3', CharacterAttributes.DoubleWidth | CharacterAttributes.DoubleHeightTop],
    ['4', CharacterAttributes.DoubleWidth | CharacterAttributes.DoubleHeightBottom],
    ['6', CharacterAttributes.DoubleWidth], ['3\x1b#5', 0],
    ['3\x1b#6', CharacterAttributes.DoubleWidth | CharacterAttributes.DoubleHeightTop],
  ])('ESC # %s', (code, want) => {
    const e = run('ab\x1b#' + code + '\rX');
    for (let c = 0; c < e.width; c++) {
      const cell = e.buffer.getCell(0, c);
      expect(cell.attributes & size).toBe(want);
      expect(cell.doubleWidth).toBe(want !== 0);
    }
  });
});

it('a CSI sequence with an intermediate byte is not the one without it', () => {
  expect(rows(run(six + '\x1b[1;1H\x1b[2 M\x1b[2 @\x1b[2$J'))).toBe('a|b|c|d|e|f');
});
