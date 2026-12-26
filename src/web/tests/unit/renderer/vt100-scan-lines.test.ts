/**
 * The scan line characters of DEC Special Graphics. The glyphs 10h to 14h of FontVT100 are one lit
 * row each (RetroCore FontVT100.cs, the source of the bytes); 0Fh is the crossing lines.
 */
import { describe, it, expect } from 'vitest';
import { FontVT100 } from '../../../shared/fonts/FontVT100';
import { BitmapFontRenderer } from '../../../shared/renderer/BitmapFontRenderer';

describe('VT100 scan lines', () => {
  it.each([
    ['o', 0x23BA, 0], ['p', 0x23BB, 2], ['q', 0x2500, 4], ['r', 0x23BC, 6], ['s', 0x23BD, 8],
  ])('%s lights one row', (_name, codepoint, row) => {
    const renderer = new BitmapFontRenderer(new FontVT100());
    const pixels = renderer.getGlyphPixels(codepoint, 1)!;
    const lit: number[] = [];
    for (let y = 0; y < pixels.length; y++) {
      if (pixels[y].includes(true)) lit.push(y);
    }
    expect(lit).toEqual([row]);
  });
});
