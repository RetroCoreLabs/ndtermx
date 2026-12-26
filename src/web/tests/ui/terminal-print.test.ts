/**
 * Terminal.onPrint: the bytes the TDV 2200 sends to its printer (print screen CSI i, the relay
 * CSI 5 i, Printer Mode Log), for a page to show or save. With a handler the printer takes every
 * byte; with none it takes nothing and the terminal waits for the CLEAR key, as the real one does
 * (TDV2200Emulator.printer, the C library's print callback). Only the TDV 2200 prints.
 */
import { describe, it, expect, afterEach } from 'vitest';
import { Terminal } from '../../shared/terminal/Terminal';

afterEach(() => { document.body.innerHTML = ''; });

function open(type: 'tdv2200' | 'tdv2215' | 'vt100'): Terminal {
  const host = document.createElement('div');
  host.style.width = '800px';
  host.style.height = '400px';
  document.body.appendChild(host);
  const term = new Terminal({ rows: 25, cols: 80, emulatorType: type });
  term.open(host);
  return term;
}

function text(chunks: Uint8Array[]): string {
  let out = '';
  for (let c = 0; c < chunks.length; c++) {
    for (let i = 0; i < chunks[c].length; i++) out += String.fromCharCode(chunks[c][i]);
  }
  return out;
}

describe('Terminal.onPrint', () => {
  it('gives the bytes of a TDV 2200 print screen', () => {
    const term = open('tdv2200');
    const got: Uint8Array[] = [];
    term.onPrint((data) => { got.push(data); });
    term.write('AB\x1b[i');
    expect(text(got)).toBe('\rAB' + '\r\n'.repeat(25));
    term.dispose();
  });

  it('keeps working after the emulator type is changed back and forth', () => {
    const term = open('vt100');
    const got: Uint8Array[] = [];
    term.onPrint((data) => { got.push(data); });
    term.setEmulatorType('tdv2200');
    term.write('\x1b[5iXY\x1b[4i');
    expect(text(got)).toBe('XY');
    term.dispose();
  });

  it('the VT100 and the TDV 2215 print nothing', () => {
    for (const type of ['vt100', 'tdv2215'] as const) {
      const term = open(type);
      const got: Uint8Array[] = [];
      term.onPrint((data) => { got.push(data); });
      term.write('AB\x1b[i\x1b[5iXY\x1b[4i');
      expect(got.length).toBe(0);
      term.dispose();
    }
  });

  it('with no handler the TDV 2200 waits for its printer until the CLEAR key', () => {
    const term = open('tdv2200');
    term.write('AB\x1b[i*');
    const emulator = (term as any)._emulator;
    expect(emulator.buffer.getCellRef(0, 2).codepoint).not.toBe(0x2A);
    emulator.clearKey();
    expect(emulator.buffer.getCellRef(0, 2).codepoint).toBe(0x2A);
    term.dispose();
  });
});
