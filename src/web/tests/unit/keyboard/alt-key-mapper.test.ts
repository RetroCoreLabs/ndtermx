/**
 * Tests for AltKeyMapper - ALT+key to TDV key, by the PC map Ronny decided
 * (src/shared/spec/tdv2200/pc-keymap.json, nd-120's Alt keys).
 */
import { describe, it, expect } from 'vitest';
import { mapAltKeyToGrid, mapAltKeyToSequence } from '../../../shared/keyboard/AltKeyMapper';

describe('AltKeyMapper', () => {
  describe('mapAltKeyToGrid', () => {
    it('should map Alt+H to HELP (G53)', () => {
      expect(mapAltKeyToGrid('h')).toBe('G53');
      expect(mapAltKeyToGrid('H')).toBe('G53');
    });

    it('should map Alt+D to C47', () => {
      expect(mapAltKeyToGrid('d')).toBe('C47');
    });

    it('should map Alt+U to FUNC (G51)', () => {
      expect(mapAltKeyToGrid('u')).toBe('G51');
    });

    it('should map Alt+P to PRINT (G52)', () => {
      expect(mapAltKeyToGrid('p')).toBe('G52');
    });

    it('should map Alt+S to STRYK (G47)', () => {
      expect(mapAltKeyToGrid('s')).toBe('G47');
    });

    it('should map Alt+M to MERK (G9)', () => {
      expect(mapAltKeyToGrid('m')).toBe('G9');
    });

    it('should map Alt+F to FELT (G10)', () => {
      expect(mapAltKeyToGrid('f')).toBe('G10');
    });

    it('should map Alt+A to ANGRE (D48)', () => {
      expect(mapAltKeyToGrid('a')).toBe('D48');
    });

    it('should map Alt+K to COPY (G48)', () => {
      expect(mapAltKeyToGrid('k')).toBe('G48');
    });

    it('should map Alt+V to AVSN (G11)', () => {
      expect(mapAltKeyToGrid('v')).toBe('G11');
    });

    it('should map Alt+1 through Alt+8 to PUSH keys', () => {
      for (let i = 1; i <= 8; i++) {
        expect(mapAltKeyToGrid(String(i))).toBe(`G${i}`);
      }
    });

    it('should map Alt+F1-F8 to PUSH keys', () => {
      for (let i = 1; i <= 8; i++) {
        expect(mapAltKeyToGrid(`F${i}`)).toBe(`G${i}`);
      }
    });

    it('should leave Alt+Delete unmapped', () => {
      expect(mapAltKeyToGrid('Delete')).toBeNull();
    });

    it('should leave Alt+PageUp unmapped', () => {
      expect(mapAltKeyToGrid('PageUp')).toBeNull();
    });

    it('should leave Alt+Backspace unmapped', () => {
      expect(mapAltKeyToGrid('Backspace')).toBeNull();
    });

    it('should return null for unmapped keys', () => {
      expect(mapAltKeyToGrid('l')).toBeNull();
      expect(mapAltKeyToGrid('0')).toBeNull();
    });

    it('should handle shifted Alt mappings for F1-F8', () => {
      for (let i = 1; i <= 8; i++) {
        expect(mapAltKeyToGrid(`F${i}`, true)).toBe(`G${i}`);
      }
    });
  });

  describe('mapAltKeyToSequence', () => {
    it('should return HELP sequence for Alt+H', () => {
      expect(mapAltKeyToSequence('h')).toBe('\x1B[46_');
    });

    it('should return EXIT sequence for Alt+X', () => {
      expect(mapAltKeyToSequence('x')).toBe('\x1B[48_');
    });

    it('should return null for PUSH keys (programmable)', () => {
      expect(mapAltKeyToSequence('1')).toBeNull(); // PUSH1 is programmable
    });

    it('should return null for unmapped keys', () => {
      expect(mapAltKeyToSequence('l')).toBeNull();
    });
  });
});
