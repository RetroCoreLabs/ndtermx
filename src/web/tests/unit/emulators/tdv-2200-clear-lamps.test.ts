/**
 * The Clear Lamps set-up (5F20: 0 Both, 1 Key, 2 Syn; CSI 61 h steps it up, CSI 61 l sets Both)
 * and the CLEAR key (F54). Measured on the TDV 2200/9 S firmware on 23 December 2026 (case 5 of
 * docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt in the C# RetroTerm repository):
 * SYN puts lamps 1 to 3 out with Both or Syn; CTRL and CLEAR (keyboard byte FB) sends nothing and
 * puts lamps 1 to 3 out with Both or Key; lamp 4 is never put out. Plain CLEAR sends ESC [ 58 _,
 * SHIFT and CLEAR ESC [ 59 _. As the C library: tdv_modes.c mode 61, clear_lamps in tdv2200.c,
 * rt_term_clear_key in term.c and keys_tdv.c.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { TDVMessageLampState } from '../../../shared/emulators/tdv/components/TDVMessageLEDs';
import { TDV2200KeyRegistry } from '../../../shared/keyboard/TDV2200KeyRegistry';

function put(e: TDV2200Emulator, text: string): void {
  e.processData(new TextEncoder().encode(text));
}
/** All four lamps on, with Clear Lamps set by n steps of CSI 61 h after CSI 61 l. */
function lit(steps: number): TDV2200Emulator {
  const e = new TDV2200Emulator(80, 25);
  put(e, '\x1b[61l' + '\x1b[61h'.repeat(steps) + '\x1b[1;2;3;4S');
  return e;
}
function lamps(e: TDV2200Emulator): boolean[] {
  const out: boolean[] = [];
  for (let lamp = 1; lamp <= 4; lamp++) out.push(e.messageLEDs.getState(lamp) !== TDVMessageLampState.Off);
  return out;
}

describe('TDV 2200 Clear Lamps set-up, CSI 61 h and l', () => {
  it('boots at Both (5F20 = 00)', () => {
    expect(new TDV2200Emulator(80, 25).clearLamps).toBe(0);
  });

  it('CSI 61 h steps Both, Key, Syn and stays at Syn; CSI 61 l goes back to Both', () => {
    const e = new TDV2200Emulator(80, 25);
    put(e, '\x1b[61h');
    expect(e.clearLamps).toBe(1);
    put(e, '\x1b[61h');
    expect(e.clearLamps).toBe(2);
    put(e, '\x1b[61h');
    expect(e.clearLamps).toBe(2);
    put(e, '\x1b[61l');
    expect(e.clearLamps).toBe(0);
  });
});

describe('TDV 2200 SYN and the CLEAR key by the Clear Lamps set-up', () => {
  it.each([
    [0, 'Both', [false, false, false, true]],
    [1, 'Key', [true, true, true, true]],
    [2, 'Syn', [false, false, false, true]],
  ])('SYN with Clear Lamps %i (%s)', (steps, _name, expected) => {
    const e = lit(steps);
    expect(lamps(e)).toEqual([true, true, true, true]);
    put(e, '\x16');
    expect(lamps(e)).toEqual(expected);
  });

  it.each([
    [0, 'Both', [false, false, false, true]],
    [1, 'Key', [false, false, false, true]],
    [2, 'Syn', [true, true, true, true]],
  ])('CTRL and CLEAR with Clear Lamps %i (%s)', (steps, _name, expected) => {
    const e = lit(steps);
    e.clearKey();
    expect(lamps(e)).toEqual(expected);
  });

  it('CTRL and CLEAR sends nothing to the host', () => {
    const e = lit(0);
    let sent = '';
    e.onDataToSend.on((d) => { sent += String.fromCharCode(...d); });
    e.clearKey();
    expect(sent).toBe('');
  });
});

describe('TDV 2200 CLEAR key codes (F54; no PC key is F54, the virtual keyboard reaches it)', () => {
  it('plain CLEAR sends ESC [ 58 _, SHIFT and CLEAR ESC [ 59 _', () => {
    expect(TDV2200KeyRegistry.getSequence('F54', true, false, false, false)).toBe('\x1b[58_');
    expect(TDV2200KeyRegistry.getSequence('F54', true, false, true, false)).toBe('\x1b[59_');
  });

  it('CTRL and CLEAR is the local CLEAR and has no code', () => {
    expect(TDV2200KeyRegistry.isLocalClear('F54', true)).toBe(true);
    expect(TDV2200KeyRegistry.isLocalClear('F54', false)).toBe(false);
    expect(TDV2200KeyRegistry.isLocalClear('F53', true)).toBe(false);
    expect(TDV2200KeyRegistry.getSequence('F54', true, false, false, true)).toBeNull();
    expect(TDV2200KeyRegistry.getSequence('F54', true, false, true, true)).toBeNull();
  });
});
