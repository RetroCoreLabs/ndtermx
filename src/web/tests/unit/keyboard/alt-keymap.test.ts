/**
 * Alt keys changed by the user, as the settings of ndtermx and the board (src/web/shared/keyboard/AltKeymap.ts).
 */
import { describe, it, expect } from 'vitest';
import { ALT_KEY_SLOTS, parseAltKeys } from '../../../shared/keyboard/AltKeymap';
import { TDVKeyboardMapper } from '../../../shared/keyboard/TDVKeyboardMapper';
import { KeyModifiers, TerminalModes } from '../../../shared/keyboard/KeyboardMapper';

describe('AltKeymap', () => {
  it('has every letter and the four other keys, as src/c/shared/terminal/keymap.c', () => {
    expect(ALT_KEY_SLOTS.length).toBe(30);
    const letters = ALT_KEY_SLOTS.map(([n]) => n).filter((n) => n.length === 1).sort().join('');
    expect(letters).toBe('ABCDEFGHIJKLMNOPQRSTUVWXYZ');
  });

  it('reads grid positions, key names and none; rejects unknown ones', () => {
    const rejected: string[] = [];
    const map = parseAltKeys({ 'alt.H': 'G53', 'ALT.s': 'hjelp', 'alt.Z': 'none',
                               'alt.1': 'G53', 'alt.Q': 'nokey' }, rejected);
    expect(map.get(72)).toBe('G53');
    expect(map.get(83)).toBe('G53');
    expect(map.get(90)).toBeNull();
    expect(rejected).toEqual(['alt.1', 'alt.Q']);
  });

  it('the mapper uses the user setting before the map, without SHIFT only', () => {
    const mapper = new TDVKeyboardMapper();
    mapper.altKeys = parseAltKeys({ 'alt.S': 'G53', 'alt.X': 'none' });
    expect(mapper.mapKey(83, KeyModifiers.Alt, TerminalModes.None)).toBe('\x1b[46_'); // HJELP
    expect(mapper.mapKey(88, KeyModifiers.Alt, TerminalModes.None)).toBeNull();
    mapper.altKeys = new Map();
    expect(mapper.mapKey(88, KeyModifiers.Alt, TerminalModes.None)).toBe('\x1b[48_'); // SLUTT
  });
});
