/**
 * The TDV 2200's character pages ESC A to ESC L in the web version: all 768 pictures, from the
 * bytes of the host through the emulator and BitmapFontRenderer.drawCharacter, dot by dot against
 * the ROM (FontTDV2200's GLYPHS, which src/c/tools/gen-tdv-font.py --verify checks against all
 * 16384 ROM bytes). The same test as the C library's check_pages (src/c/shared/ui/page_test.c).
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { BitmapFontRenderer } from '../../../shared/renderer/BitmapFontRenderer';
import { FontTDV2200, PAGE_FONT_FIRST } from '../../../shared/fonts/FontTDV2200';

const CELL_W = 8;
const CELL_H = 14;
const encoder = new TextEncoder();

/** A canvas stand-in that keeps the dots drawCharacter fills, at one pixel a dot. */
function dotsOf(renderer: BitmapFontRenderer, codepoint: number, fontNumber: number): number[] {
  const dots = new Array<number>(CELL_H).fill(0);
  const ctx = {
    fillStyle: '',
    globalAlpha: 1,
    fillRect: (x: number, y: number, w: number, h: number) => {
      for (let yy = y; yy < y + h; yy++) {
        for (let xx = x; xx < x + w; xx++) {
          if (yy >= 0 && yy < CELL_H && xx >= 0 && xx < CELL_W) dots[yy] |= 0x80 >> xx;
        }
      }
    },
    save: () => undefined, restore: () => undefined, beginPath: () => undefined,
    rect: () => undefined, clip: () => undefined, setTransform: () => undefined,
  } as unknown as CanvasRenderingContext2D;
  renderer.drawCharacter(ctx, codepoint, fontNumber, 0, 0, 0, '#0f0', CELL_W, CELL_H, 0);
  return dots;
}

describe('TDV 2200 pages ESC A to ESC L (web)', () => {
  const font = new FontTDV2200();
  const renderer = new BitmapFontRenderer(font);

  it('draws all 768 pictures as the ROM has them, a byte of 20h included', () => {
    const emu = new TDV2200Emulator(80, 24);
    let bytes = '';
    for (let page = 0; page < 12; page++) {
      for (let code = 0x20; code <= 0x5F; code++) bytes += '\x1b' + String.fromCharCode(0x41 + page, code);
      bytes += '\r\n';
    }
    emu.processData(encoder.encode(bytes));
    const wrong: string[] = [];
    for (let page = 0; page < 12; page++) {
      for (let code = 0x20; code <= 0x5F; code++) {
        const picture = (Math.floor(page / 4) + 1) * 0x100 + (code - 0x20) + 0x40 * (page % 4);
        const cell = emu.buffer.getCell(page, code - 0x20);
        const want = Array.from(font.glyphs.slice(picture * 16, picture * 16 + CELL_H));
        const got = dotsOf(renderer, cell.codepoint, cell.fontNumber);
        if (cell.fontNumber < PAGE_FONT_FIRST || got.join() !== want.join()) {
          wrong.push(`ESC ${String.fromCharCode(0x41 + page)} ${code.toString(16)}h ` +
            `(picture ${picture.toString(16)}h)`);
        }
      }
    }
    expect(wrong).toEqual([]);
  });

  it('draws ESC A space as # and ESC H $ as the filled heart (ROM bytes)', () => {
    const emu = new TDV2200Emulator(80, 24);
    emu.processData(encoder.encode('\x1bA \x1bH$'));
    const hash = emu.buffer.getCell(0, 0);
    const heart = emu.buffer.getCell(0, 1);
    expect(dotsOf(renderer, hash.codepoint, hash.fontNumber).slice(0, 6))
      .toEqual([0x28, 0x28, 0x28, 0xFE, 0x28, 0xFE]);
    expect(dotsOf(renderer, heart.codepoint, heart.fontNumber)).toEqual(
      Array.from(font.glyphs.slice(0x2C4 * 16, 0x2C4 * 16 + CELL_H)));
  });

  it('draws the letter as text in 2115 operation, as measured (A-esc-41: ESC A a gives A a)', () => {
    const emu = new TDV2200Emulator(80, 24) as unknown as TDV2200Emulator & {
      _compatibilityHandler: { set2115CompatibilityMode(on: boolean): void };
    };
    emu._compatibilityHandler.set2115CompatibilityMode(true);
    emu.processData(encoder.encode('\x1bAa'));
    expect(emu.buffer.getCell(0, 0).codepoint).toBe(0x41);
    expect(emu.buffer.getCell(0, 1).codepoint).toBe(0x61);
    expect(emu.buffer.getCell(0, 0).fontNumber).toBeLessThan(PAGE_FONT_FIRST);
  });
});
