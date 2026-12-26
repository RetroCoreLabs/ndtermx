/**
 * The Bell set-up of the TDV 2200 (RAM 5F16: On, Off). BEL (07h) goes to 2508, which sounds the
 * bell only when 5F16 is 0, On (TDV2200-9S-FIRMWARE-FINDINGS.md, control characters, and
 * ghidra-command-lists.md, the set-up table: "BEL sounds only with 5F16 = 0 (On, 1061)", in the
 * docs/spec/TDV1200/ROM folder of the C# RetroTerm repository; a ROM reading). A fresh 9 S shows
 * Bell On (measured-cr-lf-so-csi-x-2026-12-22.txt, menu page 1 row 3). As the C library's
 * sw.bell_off in src/c/shared/terminal/include/retroterm/rt_term.h. Bell has no SM / RM number
 * (table 91BA), so it is a set-up switch only.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';

function bellsFor(e: TDV2200Emulator, text: string): number {
  let bells = 0;
  const sub = e.onBell.on(() => { bells++; });
  e.processData(new TextEncoder().encode(text));
  sub.dispose();
  return bells;
}

describe('TDV 2200 Bell set-up', () => {
  it('starts On: BEL rings', () => {
    const e = new TDV2200Emulator(80, 25);
    expect(e.bellOff).toBe(false);
    expect(bellsFor(e, '\x07')).toBe(1);
  });

  it('Off: BEL rings nothing and is otherwise ignored', () => {
    const e = new TDV2200Emulator(80, 25);
    e.bellOff = true;
    expect(bellsFor(e, 'ab\x07c')).toBe(0);
    expect(e.buffer.getCell(0, 2).codepoint).toBe(0x63);
  });
});
