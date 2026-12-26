/**
 * The key registry against TDV2200KeyRegistry.cs of the C# emulator.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200KeyRegistry, LANGUAGE_CODES } from '../../../shared/keyboard/TDV2200KeyRegistry';

describe('TDV2200KeyRegistry, as TDV2200KeyRegistry.cs', () => {
  // TDV-2200/9 User's Guide 7.2 gives the same codes.
  it.each([
    ['G47', '\x04'], ['G48', '\x10'], ['G49', '\x19'], ['G51', '\x16'],
    ['E47', '\x1a'], ['E48', '\x12'], ['E49', '\x13'], ['B48', '\x1d'],
  ])('%s has a code with Extended Control Mode off', (grid, code) => {
    expect(TDV2200KeyRegistry.getSequence(grid, false, false)).toBe(code);
  });

  it('pad ENTER sends CSI 81 _ in pad Function mode and CR otherwise', () => {
    expect(TDV2200KeyRegistry.getSequence('B54', true, true)).toBe('\x1b[81_');
    expect(TDV2200KeyRegistry.getSequence('B54', true, false)).toBe('\r');
    expect(TDV2200KeyRegistry.getSequence('B54', false, true)).toBe('\r');
  });

  it.each([
    [32, 'A5'], [226, 'B0'], [90, 'B1'], [88, 'B2'], [67, 'B3'], [86, 'B4'], [66, 'B5'],
    [78, 'B6'], [77, 'B7'], [188, 'B8'], [190, 'B9'], [191, null],
  ])('PC key %i is %s', (vk, grid) => {
    expect(TDV2200KeyRegistry.getGridForVK(vk)).toBe(grid);
  });

  it('G11 is AVSN', () => {
    expect(TDV2200KeyRegistry.getKey('G11')!.name).toBe('AVSN');
    for (const language of ['no', 'dk', 'sv', 'de', 'sds', 'fao', 'is']) {
      expect(TDV2200KeyRegistry.getLabel('G11', language)!.primary).toBe('AVSN');
    }
    expect(TDV2200KeyRegistry.getLabel('G11', 'en')!.primary).toBe('PARA');
    expect(TDV2200KeyRegistry.getLabel('G11', 'fi')!.primary).toBe('KAPPALE');
  });

  it('the right SHIFT key has no text', () => {
    for (const language of LANGUAGE_CODES) {
      expect(TDV2200KeyRegistry.getLabel('B11', language)!.primary).toBe('');
    }
  });

  it.each([
    ['F48_KEY', 'F48'], ['F49_KEY', 'F49'], ['E47_KEY', 'E47'], ['E49_KEY', 'E49'],
    ['JUSTIFY', 'E48'],
  ])('the name %s is %s', (name, grid) => {
    expect(TDV2200KeyRegistry.getGridForName(name)).toBe(grid);
  });
});
