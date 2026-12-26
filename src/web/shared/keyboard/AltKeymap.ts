/**
 * The Alt keys a user can give another TDV key, the same as in ndtermx and on the RP2350pc board
 * (src/c/shared/terminal/keymap.c, its first 30 slots): Alt with every letter, and Alt with
 * Backspace, Delete, PageUp and PageDown. The names are those of the C settings file without
 * "alt.": a setting "alt.H = G53" there is { 'alt.H': 'G53' } here. A value is a grid position
 * ("G53"), a key name ("HJELP") or "none" (the Alt key sends nothing). Keys not set keep the map of
 * src/shared/spec/tdv2200/pc-keymap.json. src/c/tests/test_keys.c (test_alt_slots) checks that the C list is this list.
 */
import { TDV2200KeyRegistry } from './TDV2200KeyRegistry';

/** [name, virtual-key code] of each changeable Alt key, in the order of
 * src/c/shared/terminal/keymap.c. */
export const ALT_KEY_SLOTS: ReadonlyArray<readonly [string, number]> = [
  ['H', 72], ['S', 83], ['U', 85], ['P', 80], ['K', 75], ['V', 86], ['D', 68], ['F', 70],
  ['M', 77], ['A', 65], ['L', 76], ['R', 82], ['E', 69], ['W', 87], ['J', 74], ['I', 73],
  ['X', 88], ['B', 66], ['Q', 81], ['T', 84], ['C', 67], ['G', 71], ['N', 78], ['O', 79],
  ['Y', 89], ['Z', 90], ['Backspace', 8], ['Delete', 46], ['PageUp', 33], ['PageDown', 34],
];

/** The Alt keys set by a user: virtual-key code to grid position, or null for "none". */
export type AltKeyOverrides = Map<number, string | null>;

/**
 * Read settings such as { 'alt.H': 'G53', 'alt.S': 'none' } into overrides.
 * @param settings The settings; names are "alt." and a name of ALT_KEY_SLOTS, any case.
 * @param rejected Filled with the names whose key or value is not known; they are left out.
 */
export function parseAltKeys(settings: Readonly<Record<string, string>>,
                             rejected: string[] = []): AltKeyOverrides {
  const out: AltKeyOverrides = new Map();
  for (const [name, value] of Object.entries(settings)) {
    const slot = ALT_KEY_SLOTS.find(([n]) => `alt.${n}`.toLowerCase() === name.toLowerCase());
    const text = value.trim();
    const grid = text.toLowerCase() === 'none'
      ? null
      : (TDV2200KeyRegistry.getGridForName(text)
         ?? (TDV2200KeyRegistry.getKey(text.toUpperCase()) ? text.toUpperCase() : undefined));
    if (slot === undefined || grid === undefined) {
      rejected.push(name);
      continue;
    }
    out.set(slot[1], grid);
  }
  return out;
}
