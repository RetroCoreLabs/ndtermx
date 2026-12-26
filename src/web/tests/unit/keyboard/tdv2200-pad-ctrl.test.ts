/*
 * CTRL with a key of the TDV 2200 numeric pad sends nothing, in Numeric and in Function mode
 * (Extended Control on, CSI 80 l and CSI 80 h). Measured 24 December 2026 on the 9 S firmware in
 * RetroCore (RetroCore repository, Nuget/RetroCore.Machines.TDV2200/tests/Tdv2200NumberPadCtrlTests.cs:
 * the PC keys pressed are the 4580 keys A51, B51 to B53, C51 to C54, D51 to D53, A53 and B54), with
 * CTRL and A sending 01 in the same rig. The pad space key D54 was not pressed there and is not
 * checked. The C library's test_pad_ctrl in src/c/tests/test_keys.c.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200KeyRegistry } from '../../../shared/keyboard/TDV2200KeyRegistry';

const PAD = ['A51', 'B51', 'B52', 'B53', 'C51', 'C52', 'C53', 'C54', 'D51', 'D52', 'D53', 'A53', 'B54'];

describe('TDV 2200 CTRL with a number-pad key (measured 24 December 2026)', () => {
  it.each(PAD)('CTRL with %s sends nothing in Function mode', (grid) => {
    expect(TDV2200KeyRegistry.getSequence(grid, true, true, false, true)).toBeNull();
  });

  it.each(PAD)('CTRL with %s sends nothing in Numeric mode', (grid) => {
    expect(TDV2200KeyRegistry.getSequence(grid, true, false, false, true)).toBeNull();
  });

  it.each(PAD.filter((g) => g !== 'B54'))('%s without CTRL still sends its function code in Function mode', (grid) => {
    expect(TDV2200KeyRegistry.getSequence(grid, true, true, false, false)).toMatch(/^\x1b\[\d+_$/);
  });
});
