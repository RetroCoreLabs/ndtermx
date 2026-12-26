/**
 * The lamps of the TDV2200: the TDV 2200/9 S firmware, Rev. Lev. 22 (RetroCore TDV2200_9S.cs), CSI S
 * at 3527, R at 355E, T at 3595, DCS L at 8B9E. The same sequences as src/c/tests/test_tdv.c.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { TDV2215Emulator } from '../../../shared/emulators/tdv/TDV2215Emulator';

function lamps(text: string): string {
  const e = new TDV2200Emulator(20, 5);
  e.processData(new TextEncoder().encode(text));
  return [1, 2, 3, 4].map((n) => e.messageLEDs.getState(n)).join('');
}
function screen(text: string, e: TDV2200Emulator | TDV2215Emulator = new TDV2200Emulator(20, 5)): string {
  e.processData(new TextEncoder().encode(text));
  const lines: string[] = [];
  for (let r = 0; r < 3; r++) {
    let line = '';
    for (let c = 0; c < e.width; c++) line += e.buffer.getCell(r, c).getString();
    lines.push(line.trimEnd());
  }
  return lines.join('|');
}

describe('TDV2200 lamps', () => {
  it.each([
    ['\x1b[S\x1b[T\x1b[0S\x1b[0T', '0000'],
    ['\x1b[2S\x1b[1;3T', '2120'],
    ['\x1b[2S\x1b[1;3T\x1b[2R', '2020'],
    ['\x1b[2S\x1b[1;3T\x1b[R', '0000'],
    ['\x1b[1;2;3;4S', '1111'],
    ['\x1b[1;2;3;4S\x1b[0R', '0000'],
    ['\x1b[4;9;2S', '0100'],
    ['\x1b[5;6;7;8;1S\x1b[5T\x1b[8R', '1000'],
    ['\x1bPL11\x1b\\\x1bPL42\x1b\\\x1bPL31\x1b\\', '1012'],
    ['\x1bPL11\x1b\\\x1bPL10\x1b\\', '0000'],
    ['\x1bPL11\x1b\\\x1bPL13\x1b\\', '1000'],
    ['\x1bPL2\x1b\\', '0000'],
    ['\x1bPL1\x1a\x1b\\', '0000'],
    ['\x1b[1;2S\x1bc', '0000'],
  ])('%j gives lamps %s', (text, want) => {
    expect(lamps(text)).toBe(want);
  });

  it('S and T do not scroll on a TDV2200, and do on a TDV2215', () => {
    const three = 'one\r\ntwo\r\nthree\x1b[1S';
    expect(screen(three + '\x1b[2T')).toBe('one|two|three');
    expect(screen(three, new TDV2215Emulator(20, 5))).toBe('two|three|');
  });

  it.each([
    ['\x1bPL1x1ab', 'ab||'], ['\x1bPL5yz', 'yz||'], ['\x1bPL0vw', 'vw||'], ['\x1bPL11\x1b\\ok', 'ok||'],
  ])('%j leaves %j on the screen', (text, want) => {
    expect(screen(text)).toBe(want);
  });

  it('tells of a change once', () => {
    const e = new TDV2200Emulator(20, 5);
    let count = 0;
    e.messageLEDs.onStateChanged.on(() => { count++; });
    e.processData(new TextEncoder().encode('\x1b[1S\x1b[1S'));
    expect(count).toBe(1);
  });
});
