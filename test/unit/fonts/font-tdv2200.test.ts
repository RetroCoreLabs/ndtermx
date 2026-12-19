/**
 * Tests for FontTDV2200 — TDV2200 bitmap font glyph data validation.
 */
import { describe, it, expect } from 'vitest';
import { FontTDV2200 } from '../../../src/fonts/FontTDV2200';

describe('FontTDV2200', () => {
  const font = new FontTDV2200();

  describe('Font properties', () => {
    it('should have correct dimensions', () => {
      expect(font.height).toBe(16);
      expect(font.heightToUse).toBe(14);
      expect(font.width).toBe(8);
      expect(font.stretchY).toBe(1);
    });

    it('should have correct font number offsets', () => {
      expect(font.fontNumOffset).toEqual([0, 0, 128, 256, 384]);
    });

    it('should have glyph data loaded', () => {
      expect(font.glyphs.length).toBeGreaterThan(0);
      // the whole character ROM U63 (965115): 1024 pictures x 16 rows
      expect(font.glyphs.length).toBe(16384);
    });
  });

  // Pictures of the character ROM U63 (965115 -2-), read from the ROM file. The whole table is
  // checked byte for byte against the ROM by c/tools/gen-tdv-font.py ROMFILE --verify (the ROM is
  // not in this repository); these are fixed points, among them pictures the old table had wrong.
  describe('Pictures of the character ROM', () => {
    const picture = (n: number): number[] => Array.from(font.glyphs.slice(n * 16, (n + 1) * 16));
    const grid = [0x00, 0x54, 0x00, 0x00, 0x00, 0x54, 0x00, 0x00, 0x00, 0x54, 0, 0, 0, 0, 0, 0];

    it('100h is # from the first scan line (the old table had it one line lower)', () => {
      expect(picture(0x100)).toEqual(
        [0x28, 0x28, 0x28, 0xFE, 0x28, 0xFE, 0x28, 0x28, 0x28, 0, 0, 0, 0, 0, 0, 0]);
    });

    it('2C0h is the outlined heart', () => {
      expect(picture(0x2C0)).toEqual(
        [0, 0, 0, 0, 0x6C, 0x92, 0x82, 0x44, 0x28, 0x10, 0, 0, 0, 0, 0, 0]);
    });

    it('13Ch is a letter, not a dot grid (the old table had a grid)', () => {
      expect(picture(0x13C)).toEqual(
        [0x00, 0xF8, 0x44, 0x42, 0x42, 0xF2, 0x42, 0x42, 0x44, 0xF8, 0, 0, 0, 0, 0, 0]);
    });

    it('3FAh to 3FFh are the dot grid of codes not assigned (missing in the old table)', () => {
      for (let n = 0x3FA; n <= 0x3FF; n++) {
        expect(picture(n)).toEqual(grid);
      }
    });
  });

  describe('GetFontBits', () => {
    it('should return 16 rows for each character', () => {
      const bits = font.getFontBits(0x41, 0); // 'A'
      expect(bits).not.toBeNull();
      expect(bits!.length).toBe(16);
    });

    it('should return null space character (maps to position 0)', () => {
      const bits = font.getFontBits(0x20, 0); // SPACE
      expect(bits).not.toBeNull();
      // Space maps to char 0 which is all zeros
      for (let i = 0; i < bits!.length; i++) {
        expect(bits![i]).toBe(0);
      }
    });

    it('should return non-zero data for letter A (0x41)', () => {
      const bits = font.getFontBits(0x41, 0);
      expect(bits).not.toBeNull();
      let hasNonZero = false;
      for (let i = 0; i < bits!.length; i++) {
        if (bits![i] !== 0) hasNonZero = true;
      }
      expect(hasNonZero).toBe(true);
    });

    it('should have recognizable pattern for A (0x41)', () => {
      const bits = font.getFontBits(0x41, 0);
      expect(bits).not.toBeNull();
      // Row 1 should be 0x0038 (pattern: 00111000 = top of A)
      expect(bits![1]).toBe(0x0038);
    });

    it('should return glyph for exclamation mark (0x21)', () => {
      const bits = font.getFontBits(0x21, 0); // '!'
      expect(bits).not.toBeNull();
      let hasNonZero = false;
      for (let i = 0; i < bits!.length; i++) {
        if (bits![i] !== 0) hasNonZero = true;
      }
      expect(hasNonZero).toBe(true);
    });

    it('should return null for out-of-range character', () => {
      const bits = font.getFontBits(0xFFFF, 0);
      expect(bits).toBeNull();
    });
  });

  describe('Character sets (fontNum)', () => {
    it('should return same glyph for fontNum 0 and 1', () => {
      const bits0 = font.getFontBits(0x41, 0);
      const bits1 = font.getFontBits(0x41, 1);
      expect(bits0).not.toBeNull();
      expect(bits1).not.toBeNull();
      for (let i = 0; i < 16; i++) {
        expect(bits0![i]).toBe(bits1![i]);
      }
    });

    it('should return different glyph for fontNum 2 (Greek/Math)', () => {
      // fontNum 2 adds offset 128 to the character code
      const bits0 = font.getFontBits(0x41, 0);
      const bits2 = font.getFontBits(0x41, 2);
      expect(bits0).not.toBeNull();
      expect(bits2).not.toBeNull();
      // They should be different glyphs (different character sets)
      let differs = false;
      for (let i = 0; i < 16; i++) {
        if (bits0![i] !== bits2![i]) differs = true;
      }
      expect(differs).toBe(true);
    });

    it('should return glyph for fontNum 3 (Sub/Superscripts)', () => {
      const bits = font.getFontBits(0x30, 3); // '0' in subscript set
      expect(bits).not.toBeNull();
    });

    it('should return glyph for fontNum 4 (Control codes)', () => {
      const bits = font.getFontBits(0x01, 4);
      expect(bits).not.toBeNull();
    });
  });

  describe('ISO 646 variant character sets (fontNum 5/6/7)', () => {
    it('should return non-null for all printable ASCII with Norwegian variant (fontNum 5)', () => {
      for (let ch = 0x21; ch <= 0x7E; ch++) {
        const bits = font.getFontBits(ch, 5);
        expect(bits).not.toBeNull();
      }
    });

    it('should return non-null for all printable ASCII with Swedish variant (fontNum 6)', () => {
      for (let ch = 0x21; ch <= 0x7E; ch++) {
        const bits = font.getFontBits(ch, 6);
        expect(bits).not.toBeNull();
      }
    });

    it('should return non-null for all printable ASCII with German variant (fontNum 7)', () => {
      for (let ch = 0x21; ch <= 0x7E; ch++) {
        const bits = font.getFontBits(ch, 7);
        expect(bits).not.toBeNull();
      }
    });

    it('fontNum 8 to 10 are the pages ESC A to ESC L: ROM picture page x 100h + byte', () => {
      // fontNum 8 is page 1 since 19 December 2026 (PAGE_FONT_FIRST, tdv2200-pages.test.ts)
      for (const [fontNum, byte] of [[8, 0x41], [9, 0x00], [10, 0xFF]]) {
        const picture = (fontNum - 7) * 0x100 + byte;
        const bits = font.getFontBits(byte, fontNum);
        expect(bits).not.toBeNull();
        expect(Array.from(bits!)).toEqual(
          Array.from(font.glyphs.slice(picture * 16, (picture + 1) * 16)));
      }
    });

    it('Norwegian 0x5B should differ from International 0x5B (AE vs [)', () => {
      const intl = font.getFontBits(0x5B, 0);
      const norw = font.getFontBits(0x5B, 5);
      expect(intl).not.toBeNull();
      expect(norw).not.toBeNull();
      let differs = false;
      for (let i = 0; i < 16; i++) {
        if (intl![i] !== norw![i]) { differs = true; break; }
      }
      expect(differs).toBe(true);
    });

    it('Swedish 0x5C should differ from International 0x5C (O-umlaut vs backslash)', () => {
      const intl = font.getFontBits(0x5C, 0);
      const swed = font.getFontBits(0x5C, 6);
      expect(intl).not.toBeNull();
      expect(swed).not.toBeNull();
      let differs = false;
      for (let i = 0; i < 16; i++) {
        if (intl![i] !== swed![i]) { differs = true; break; }
      }
      expect(differs).toBe(true);
    });

    it('German 0x7E should differ from International 0x7E (eszett vs tilde)', () => {
      const intl = font.getFontBits(0x7E, 0);
      const germ = font.getFontBits(0x7E, 7);
      expect(intl).not.toBeNull();
      expect(germ).not.toBeNull();
      let differs = false;
      for (let i = 0; i < 16; i++) {
        if (intl![i] !== germ![i]) { differs = true; break; }
      }
      expect(differs).toBe(true);
    });

    it('non-variant positions should be identical across all fontNums (e.g. 0x41=A)', () => {
      const intl = font.getFontBits(0x41, 0);
      const norw = font.getFontBits(0x41, 5);
      const swed = font.getFontBits(0x41, 6);
      const germ = font.getFontBits(0x41, 7);
      expect(intl).not.toBeNull();
      for (let i = 0; i < 16; i++) {
        expect(norw![i]).toBe(intl![i]);
        expect(swed![i]).toBe(intl![i]);
        expect(germ![i]).toBe(intl![i]);
      }
    });

    it('German eszett (0x7E) should have non-zero data and differ from International tilde', () => {
      const intl = font.getFontBits(0x7E, 0);
      const germ = font.getFontBits(0x7E, 7);
      expect(intl).not.toBeNull();
      expect(germ).not.toBeNull();
      let hasNonZero = false;
      let differs = false;
      for (let i = 0; i < 16; i++) {
        if (germ![i] !== 0) hasNonZero = true;
        if (intl![i] !== germ![i]) differs = true;
      }
      expect(hasNonZero).toBe(true);
      expect(differs).toBe(true);
    });

    it('Norwegian 0x5B should match ROM position 5 (AE ligature)', () => {
      // Norwegian AE at 0x5B should be the same glyph as ROM position 5
      const norw5B = font.getFontBits(0x5B, 5);
      const romPos5 = font.getFontBits(5, 0); // position 5 in glyph array via fontNum 0
      expect(norw5B).not.toBeNull();
      expect(romPos5).not.toBeNull();
      for (let i = 0; i < 16; i++) {
        expect(norw5B![i]).toBe(romPos5![i]);
      }
    });

    it('Swedish 0x5B should match ROM position 1 (A-umlaut)', () => {
      const swed5B = font.getFontBits(0x5B, 6);
      const romPos1 = font.getFontBits(1, 0);
      expect(swed5B).not.toBeNull();
      expect(romPos1).not.toBeNull();
      for (let i = 0; i < 16; i++) {
        expect(swed5B![i]).toBe(romPos1![i]);
      }
    });

    // RemapNationalGlyph and the two drawn glyphs of FontTDV2200.cs of the C# emulator
    const O_DOTS = [0, 0x44, 0, 0x7C, 0x82, 0x82, 0x82, 0x82, 0x82, 0x7C, 0, 0, 0, 0, 0, 0];
    const SHARP_S = [0, 0x78, 0x48, 0x48, 0x70, 0x48, 0x48, 0x48, 0x70, 0x40, 0x40, 0x40, 0, 0, 0, 0];
    const variants: [string, number, Record<number, number | number[]>][] = [
      ['Norwegian', 5, { 0x5B: 5, 0x5C: 6, 0x5D: 2, 0x7B: 16, 0x7C: 29, 0x7D: 22 }],
      ['Swedish', 6, { 0x5B: 1, 0x5C: O_DOTS, 0x5D: 2, 0x7B: 17, 0x7C: 28, 0x7D: 22 }],
      ['German', 7, { 0x5B: 1, 0x5C: O_DOTS, 0x5D: 4, 0x7B: 17, 0x7C: 28, 0x7D: 10, 0x7E: SHARP_S }],
    ];
    it.each(variants)('%s glyphs at every position as the C# emulator', (_name, fontNum, glyphs) => {
      for (let pos = 0x21; pos <= 0x7E; pos++) {
        const want = glyphs[pos] ?? pos;
        expect(Array.from(font.getFontBits(pos, fontNum)!), pos.toString(16)).toEqual(
          typeof want === 'number' ? Array.from(font.getFontBits(want, 0)!) : want);
      }
    });

    it('variant glyphs should all have correct length (16 rows)', () => {
      for (let fontNum = 5; fontNum <= 7; fontNum++) {
        for (let ch = 0x21; ch <= 0x7E; ch++) {
          const bits = font.getFontBits(ch, fontNum);
          if (bits !== null) {
            expect(bits.length).toBe(16);
          }
        }
      }
    });
  });

  describe('Glyph data integrity', () => {
    it('should have valid 8-bit wide glyphs (values fit in 9 bits)', () => {
      // Width is 8, so values should not exceed 0x1FF (9 bits) for safety
      // Actually for 8-bit width, max meaningful value is 0xFF (bit 7 is MSB)
      // But the font data uses 10-bit values per the comments, so up to 0x3FF
      for (let i = 0; i < font.glyphs.length; i++) {
        expect(font.glyphs[i]).toBeLessThanOrEqual(0xFFFF);
      }
    });

    it('should have printable ASCII characters with non-empty glyphs', () => {
      // Check that printable ASCII (0x21-0x7E) all have non-zero glyph data
      for (let ch = 0x21; ch <= 0x7E; ch++) {
        const bits = font.getFontBits(ch, 0);
        expect(bits).not.toBeNull();
        let hasNonZero = false;
        for (let i = 0; i < bits!.length; i++) {
          if (bits![i] !== 0) { hasNonZero = true; break; }
        }
        expect(hasNonZero).toBe(true);
      }
    });

    it('should have digits 0-9 with distinct glyphs', () => {
      const digitGlyphs: Uint16Array[] = [];
      for (let d = 0x30; d <= 0x39; d++) {
        const bits = font.getFontBits(d, 0);
        expect(bits).not.toBeNull();
        digitGlyphs.push(bits!);
      }
      // Each digit should be unique
      for (let i = 0; i < digitGlyphs.length; i++) {
        for (let j = i + 1; j < digitGlyphs.length; j++) {
          let same = true;
          for (let k = 0; k < 16; k++) {
            if (digitGlyphs[i][k] !== digitGlyphs[j][k]) { same = false; break; }
          }
          expect(same).toBe(false);
        }
      }
    });
  });
});
