/**
 * TDV keyboard mapper using TDV2200KeyRegistry as single source of truth.
 * Handles Extended Control Mode (CSI nn _ sequences), Simple ASCII Mode (C0 codes),
 * and Numeric Pad Function Mode.
 *
 * Resolution order:
 * 1. Alt key bindings (Alt+H → HELP, etc.)
 * 2. CTRL with a key that has a TDV key of its own (Ctrl+Tab = F47), else control codes
 * 3. 2115 mode, or Extended Control Mode off: the simple code of the key, when it has one
 * 4. Registry lookup (fixed keys=C0, function/editing=CSI nn _)
 * 5. No fallback — keys without TDV equivalents return null
 */

import type { IKeyboardMapper } from './KeyboardMapper';
import { KeyModifiers, TerminalModes, mapUniversalControl } from './KeyboardMapper';
import { TDV2200KeyRegistry } from './TDV2200KeyRegistry';
import type { LanguageCode } from './TDV2200KeyRegistry';
import type { AltKeyOverrides } from './AltKeymap';

/** The ASCII characters whose places the national sets use for letters. */
const NATIONAL_PLACES = '#@[\\]^`{|}~';

/**
 * The characters of each national set at NATIONAL_PLACES, a space where the set has the ASCII one.
 * GetISO646ForLanguage in TDVCharacterSets.cs of the C# emulator.
 */
const NORWEGIAN = ' \u00C4\u00C6\u00D8\u00C5\u00DC\u00E4\u00E6\u00F8\u00E5\u00FC';
const SWEDISH = ' \u00C9\u00C4\u00D6\u00C5\u00DC\u00E9\u00E4\u00F6\u00E5\u00FC';
const FINNISH = '  \u00C4\u00D6\u00C5\u00DC\u00E9\u00E4\u00F6\u00E5\u00FC';
const GERMAN = ' \u00A7\u00C4\u00D6\u00DC  \u00E4\u00F6\u00FC\u00DF';
const FRENCH = '\u00A3\u00E0\u00B0\u00E7\u00A7  \u00E9\u00F9\u00E8\u00A8';
const UK = '\u00A3          ';
const NATIONAL_SETS: Readonly<Partial<Record<LanguageCode, string>>> = {
  no: NORWEGIAN, dk: NORWEGIAN, sds: NORWEGIAN, sv: SWEDISH, fi: FINNISH,
  de: GERMAN, ch: GERMAN, fr: FRENCH, en: UK,
};

/**
 * The 7-bit code a national character has in the set of a language, as a character.
 * Other characters are returned as they are.
 */
export function remapNationalCharacter(char: string, language: LanguageCode): string {
  if (char.length !== 1 || char.charCodeAt(0) < 0x80) return char;
  const at = (NATIONAL_SETS[language] ?? '').indexOf(char);
  return at < 0 ? char : NATIONAL_PLACES[at];
}

export class TDVKeyboardMapper implements IKeyboardMapper {
  /** Alt keys the user gave another TDV key (null: sends nothing); see AltKeymap.ts. */
  altKeys: AltKeyOverrides = new Map();

  /** Whether Extended Control Mode is active (CSI sequences vs C0 codes) */
  extendedControlMode: boolean = true;

  /** Whether Numeric Pad Function Mode is active */
  numericPadFuncMode: boolean = false;

  /** Current keyboard language for ISO 646 remapping */
  language: LanguageCode = 'no';

  /** The programmed string of PUSH key 1 to 16 (9 to 16 are shifted); null when there is none */
  pushKeyString: ((keyNumber: number) => string | null) | null = null;

  mapKey(keyCode: number, modifiers: KeyModifiers, terminalModes: TerminalModes): string | null {
    // 1. Alt key bindings (Alt+H → HELP, etc.): ALT alone, or ALT and SHIFT
    const shift = !!(modifiers & KeyModifiers.Shift);
    if ((modifiers & ~KeyModifiers.Shift) === KeyModifiers.Alt) {
      // As rt_keymap_alt in src/c/shared/terminal/keymap.c: the user's setting, without SHIFT only.
      if (!shift && this.altKeys.has(keyCode) && this.altKeys.get(keyCode) === null) return null;
      const own = shift ? undefined : this.altKeys.get(keyCode);
      const target = own
        ?? (shift
          ? TDV2200KeyRegistry.getDefaultAltShiftTarget(keyCode)
          : TDV2200KeyRegistry.getDefaultAltTarget(keyCode));
      if (target) {
        const key = TDV2200KeyRegistry.getKey(target);
        if (key && key.isProgrammable) {
          const keyNumber = parseInt(target.substring(1), 10) + (shift ? 8 : 0);
          return this.pushKeyString ? this.pushKeyString(keyNumber) : null;
        }
        const seq = TDV2200KeyRegistry.getSequence(target, true, false, shift, false);
        if (seq !== null) return seq;
      }
    }

    // 2. A Ctrl key with a TDV key of its own: Ctrl chose the key and is not pressed on the 4580
    const ctrlTarget = (modifiers & ~KeyModifiers.Shift) === KeyModifiers.Ctrl
      ? TDV2200KeyRegistry.getCtrlTarget(keyCode) : null;
    if (ctrlTarget !== null) {
      modifiers &= ~KeyModifiers.Ctrl;
    } else {
      // Control codes
      const control = mapUniversalControl(keyCode, modifiers);
      if (control !== null) return control;
    }

    const grid = ctrlTarget
      ?? ((modifiers & KeyModifiers.Alt) ? null : TDV2200KeyRegistry.getGridForVK(keyCode));
    if (grid !== null) {
      // 3. Simple codes. With Extended Control Mode off the real 2200/9 S (EPROMs U93/U32,
      // keyboard ROM 965313, measured 6 December 2026, src/shared/spec/tdv2200/keys.json) sends the
      // plain code with SHIFT held too (F47 and A49 09, D47 06, D99 07), and a key without a plain
      // code sends nothing (G52 SKRIV, G53 HJELP, G54 SLUTT), with or without SHIFT: neither
      // SHIFT nor the lack of a plain code picks the extended code. As rt_keys_tdv_host in
      // src/c/shared/terminal/keys_tdv.c. CTRL still goes on to the registry (it is checked against
      // keys.json in the C tests, not here).
      const isSimple = !this.extendedControlMode || !!(terminalModes & TerminalModes.TDV2115Mode);
      if (isSimple && (modifiers & ~KeyModifiers.Shift) === KeyModifiers.None) {
        return TDV2200KeyRegistry.getSequence(grid, false, false);
      }

      // 4. Registry lookup
      const ctrl = !!(modifiers & KeyModifiers.Ctrl);
      const seq = TDV2200KeyRegistry.getSequence(
        grid, true, this.numericPadFuncMode && !isSimple, shift, ctrl);
      if (seq !== null) return seq;
    }

    // 5. No fallback
    return null;
  }

  /**
   * Remap an 8-bit ISO 8859-1 character to 7-bit ISO 646 national variant.
   * Returns the remapped character, or the original if no mapping exists.
   */
  remapCharacter(char: string): string {
    return remapNationalCharacter(char, this.language);
  }
}
