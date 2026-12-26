/**
 * The keyboard mappers against KeyboardMapper.cs and TDVCharacterSets.cs of the C# emulator.
 */
import { describe, it, expect } from 'vitest';
import {
  VT100KeyboardMapper, KeyModifiers, TerminalModes, domKeyToVK,
} from '../../../shared/keyboard/KeyboardMapper';
import { TDVKeyboardMapper } from '../../../shared/keyboard/TDVKeyboardMapper';
import type { LanguageCode } from '../../../shared/keyboard/TDV2200KeyRegistry';

const CTRL = KeyModifiers.Ctrl;
const SHIFT = KeyModifiers.Shift;
const ALT = KeyModifiers.Alt;
const META = KeyModifiers.Meta;
const NONE = KeyModifiers.None;

const mappers = [
  ['VT100', () => new VT100KeyboardMapper()],
  ['TDV', () => new TDVKeyboardMapper()],
] as const;

describe.each(mappers)('%s: MapUniversalControl', (_name, create) => {
  it.each([
    [65, CTRL, '\x01'], [90, CTRL, '\x1a'], [32, CTRL, '\x00'], [8, CTRL, '\x00'],
    [226, CTRL, '\x1c'], [221, CTRL, '\x1d'], [54, CTRL, '\x1e'], [54, CTRL | SHIFT, '\x1e'],
    [65, CTRL | SHIFT, null], [65, NONE, null], [54, NONE, null],
  ])('key %i with modifiers %i', (vk, modifiers, code) => {
    expect(create().mapKey(vk, modifiers as KeyModifiers, TerminalModes.None)).toBe(code);
  });
});

describe('VT100KeyboardMapper', () => {
  it.each([
    [124, '25'], [125, '26'], [126, '28'], [127, '29'],
    [128, '31'], [129, '32'], [130, '33'], [131, '34'],
  ])('key %i of F13 to F20 is CSI %s ~', (vk, number) => {
    const mapper = new VT100KeyboardMapper();
    expect(mapper.mapKey(vk, NONE, TerminalModes.None)).toBe(`\x1b[${number}~`);
    expect(domKeyToVK(`F${vk - 111}`)).toBe(vk);
  });

  it.each([
    [96, 'p'], [105, 'y'], [106, 'j'], [107, 'k'], [108, 'l'], [109, 'm'], [110, 'n'], [111, 'o'],
  ])('pad key %i is SS3 %s with application keypad', (vk, mark) => {
    const mapper = new VT100KeyboardMapper();
    expect(mapper.mapKey(vk, NONE, TerminalModes.ApplicationKeypad)).toBe(`\x1bO${mark}`);
    expect(mapper.mapKey(vk, CTRL, TerminalModes.ApplicationKeypad)).toBeNull();
    expect(mapper.mapKey(vk, NONE, TerminalModes.None)).toBeNull();
  });
});

describe('TDVKeyboardMapper', () => {
  it('an ALT binding needs ALT alone, or ALT and SHIFT', () => {
    const mapper = new TDVKeyboardMapper();
    expect(mapper.mapKey(72, ALT, TerminalModes.None)).toBe('\x1b[46_');
    expect(mapper.mapKey(72, ALT | CTRL, TerminalModes.None)).toBeNull();
    expect(mapper.mapKey(72, ALT | META, TerminalModes.None)).toBeNull();
    expect(mapper.mapKey(88, ALT, TerminalModes.None)).toBe('\x1b[48_'); // Alt+X: SLUTT
  });

  it('ALT with a PUSH key sends the programmed string', () => {
    const mapper = new TDVKeyboardMapper();
    const asked: number[] = [];
    mapper.pushKeyString = (n) => { asked.push(n); return n === 2 ? 'two' : null; };
    expect(mapper.mapKey(50, ALT, TerminalModes.None)).toBe('two');
    expect(mapper.mapKey(112, ALT | SHIFT, TerminalModes.None)).toBeNull();
    expect(asked).toEqual([2, 9]);
  });

  it.each([
    // Keys of the PC map Ronny decided (src/shared/spec/tdv2200/pc-keymap.json): Tab = tab right
    // (A49), PageUp = ROLLUP (D47), Delete = DEL (E14), Insert = INNS (D99).
    [9, '\x09'], [33, '\x06'], [46, '\x7f'], [45, '\x07'],
    // F9 = HJELP (G53): no plain code, so nothing with Extended Control Mode off (measured on the
    // 2200/9 S firmware, src/shared/spec/tdv2200/keys.json G53 state A: nothing); until 23 December
    // 2026 this pinned the extended code.
    [120, null],
  ])('key %i in 2115 mode', (vk, code) => {
    const mapper = new TDVKeyboardMapper();
    expect(mapper.mapKey(vk, NONE, TerminalModes.TDV2115Mode)).toBe(code);
    mapper.extendedControlMode = false;
    expect(mapper.mapKey(vk, NONE, TerminalModes.None)).toBe(code);
  });

  // SHIFT does not pick the extended code with Extended Control Mode off: Shift+PageUp is ROLLUP
  // (D47) with SHIFT, which sends 06 (measured on the 2200/9 S firmware,
  // src/shared/spec/tdv2200/keys.json D47 state A shift: 06). Until 23 December 2026 this pinned
  // CSI 29 _.
  it('SHIFT in 2115 mode gives the plain code', () => {
    const mapper = new TDVKeyboardMapper();
    expect(mapper.mapKey(33, SHIFT, TerminalModes.TDV2115Mode)).toBe('\x06'); // Shift+PageUp
  });

  // GetISO646ForLanguage: the characters at 23 40 5B 5C 5D 5E 60 7B 7C 7D 7E, _ where ASCII.
  it.each([
    ['no', '_ÄÆØÅÜäæøåü'], ['dk', '_ÄÆØÅÜäæøåü'], ['sds', '_ÄÆØÅÜäæøåü'],
    ['sv', '_ÉÄÖÅÜéäöåü'], ['fi', '__ÄÖÅÜéäöåü'], ['de', '_§ÄÖÜ__äöüß'], ['ch', '_§ÄÖÜ__äöüß'],
    ['fr', '£à°ç§__éùè¨'], ['en', '£__________'],
    ['us', '___________'], ['fao', '___________'], ['is', '___________'],
  ])('national codes of %s', (language, set) => {
    const mapper = new TDVKeyboardMapper();
    mapper.language = language as LanguageCode;
    const codes = '#@[\\]^`{|}~';
    for (let cp = 0xA0; cp < 0x180; cp++) {
      const c = String.fromCharCode(cp);
      const at = set.indexOf(c);
      expect(mapper.remapCharacter(c)).toBe(at < 0 ? c : codes[at]);
    }
  });
});
