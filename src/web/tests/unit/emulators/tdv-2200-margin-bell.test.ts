/**
 * The margin bell of the TDV 2200 (mode 54 MB). Measured on the TDV 2200/9 S firmware on
 * 23 December 2026 (RetroCore Nuget/RetroCore.Machines.TDV2200/tests/Tdv2200MarginBellTests.cs):
 * with the factory set-up the bell rings once, on the 72nd character of a single-width line;
 * after CSI 54 h it does not ring; after CSI 54 l it rings on the 72nd again (2215 8.7.1: RM on,
 * SM off). As the C library: margin_bell in src/c/shared/terminal/tdv2200.c and mode 54 in
 * src/c/shared/terminal/tdv_modes.c. A double-width line is not built (RetroTerm BUGS.md B85).
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';

function put(e: TDV2200Emulator, text: string): void {
  e.processData(new TextEncoder().encode(text));
}

/** Sends 80 characters one at a time and lists the ones after which the bell rang. */
function ringsAt(e: TDV2200Emulator, counter: { bells: number }): string {
  let at = '';
  for (let n = 1; n <= 80; n++) {
    const before = counter.bells;
    put(e, 'a');
    if (counter.bells !== before) at += n + ' ';
  }
  return at;
}

describe('TDV 2200 margin bell, mode 54', () => {
  it('rings once, on the 72nd character', () => {
    const e = new TDV2200Emulator(80, 25);
    const counter = { bells: 0 };
    e.onBell.on(() => { counter.bells++; });
    expect(ringsAt(e, counter)).toBe('72 ');
  });

  it('CSI 54 h turns it off and CSI 54 l turns it on again', () => {
    const e = new TDV2200Emulator(80, 25);
    const counter = { bells: 0 };
    e.onBell.on(() => { counter.bells++; });
    put(e, '\x1b[66h\x1b[54h\r\n');
    expect(ringsAt(e, counter)).toBe('');
    put(e, '\x1b[54l\r\n');
    expect(ringsAt(e, counter)).toBe('72 ');
  });
});
