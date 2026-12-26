/**
 * The TDV 2200's national positions in the web version, as the C library's test_national
 * (src/c/tests/test_fonts.c): a national position (# $ % & ' @ [ \ ] ^ _ ` { | } ~) is stored as
 * the byte of the table at U93 2A2C for its position and national column (U93 2B2C), and drawn as
 * ROM picture 100h + that byte, page 1 of the character ROM U63. Each of the 12 national columns
 * of the set-up list (CSI n U, n = column + 1, U93 34F0), every position, through the emulator
 * and BitmapFontRenderer.drawCharacter; and [ of each column against the ROM's own rows
 * (965115 -2-, read 22 December 2026). The cell keeps its character as text.
 */
import { describe, it, expect } from 'vitest';
import { TDV2200Emulator } from '../../../shared/emulators/tdv/TDV2200Emulator';
import { BitmapFontRenderer, cellGlyphSource } from '../../../shared/renderer/BitmapFontRenderer';
import { FontTDV2200 } from '../../../shared/fonts/FontTDV2200';
import { NATIONAL_POSITIONS, NATIONAL_STORE } from '../../../shared/emulators/tdv/TDV2200NationalStore';

const CELL_W = 8;
const CELL_H = 14;
const encoder = new TextEncoder();

/** The stored byte of [ for national columns 0 to 11 (U93 2A8C-2A97). */
const BRACKET_BYTE = [0x02, 0x02, 0x0B, 0x02, 0x2D, 0x14, 0x0B, 0x2D, 0x1F, 0x14, 0x0B, 0x3D];
/** U63 965115 -2-, pictures 102, 10B, 12D, 114, 11F and 13D, scan lines 1-14. */
const ROM_ROWS: Record<number, number[]> = {
  0x02: [0x00, 0x7E, 0x90, 0x90, 0x90, 0xFE, 0x90, 0x90, 0x90, 0x9E, 0x00, 0x00, 0x00, 0x00],
  0x0B: [0x00, 0x44, 0x00, 0x38, 0x44, 0x82, 0xFE, 0x82, 0x82, 0x82, 0x00, 0x00, 0x00, 0x00],
  0x2D: [0x00, 0x3C, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x3C, 0x00, 0x00, 0x00, 0x00],
  0x14: [0x00, 0x30, 0x48, 0x48, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
  0x1F: [0x00, 0x3C, 0x42, 0x80, 0x80, 0x80, 0x80, 0x80, 0x42, 0x3C, 0x10, 0x08, 0x04, 0x18],
  0x3D: [0x00, 0xE0, 0x40, 0x7C, 0x42, 0x42, 0x42, 0x7C, 0x40, 0xE0, 0x00, 0x00, 0x00, 0x00],
};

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

describe('TDV 2200 national positions drawn from the ROM (web)', () => {
  const font = new FontTDV2200();
  const renderer = new BitmapFontRenderer(font);

  it('draws every position of the 12 national columns as ROM picture 100h + the stored byte', () => {
    const wrong: string[] = [];
    for (let column = 0; column < 12; column++) {
      const emu = new TDV2200Emulator(80, 25);
      emu.processData(encoder.encode(`\x1b[${column + 1}U${NATIONAL_POSITIONS}`));
      for (let at = 0; at < 16; at++) {
        const cell = emu.buffer.getCell(0, at);
        const picture = 0x100 + NATIONAL_STORE[at][column];
        const want = Array.from(font.glyphs.slice(picture * 16, picture * 16 + CELL_H));
        const source = cellGlyphSource(cell);
        const got = dotsOf(renderer, source.code, source.font);
        if (got.join() !== want.join()) wrong.push(`column ${column} ${NATIONAL_POSITIONS[at]}`);
        if (cell.codepoint !== NATIONAL_POSITIONS.charCodeAt(at)) {
          wrong.push(`column ${column} ${NATIONAL_POSITIONS[at]} text ${cell.codepoint}`);
        }
      }
      const bracket = cellGlyphSource(emu.buffer.getCell(0, 6));
      if (dotsOf(renderer, bracket.code, bracket.font).join() !== ROM_ROWS[BRACKET_BYTE[column]].join()) {
        wrong.push(`column ${column} [ against the ROM rows`);
      }
    }
    expect(wrong).toEqual([]);
  });

  it('draws [ with ESC % N as the ROM AE (column 0, stored 02), CSI 20 U back to the set-up choice', () => {
    const emu = new TDV2200Emulator(80, 25);
    emu.processData(encoder.encode('\x1b%N[\x1b[5U[\x1b[20U[A'));
    const drawn = (col: number) => {
      const source = cellGlyphSource(emu.buffer.getCell(0, col));
      return dotsOf(renderer, source.code, source.font).join();
    };
    expect(drawn(0)).toBe(ROM_ROWS[0x02].join());
    expect(drawn(1)).toBe(ROM_ROWS[0x2D].join());
    expect(drawn(2)).toBe(ROM_ROWS[0x02].join());
    expect(drawn(3)).toBe(Array.from(font.glyphs.slice(0x41 * 16, 0x41 * 16 + CELL_H)).join());
  });

  it('draws every position under ESC % N, S and G (fonts 5 to 7) as ROM picture 100h + the stored byte', () => {
    // national columns 0, 2 and 6 (Norwegian, Swedish, German); the cells are in fonts 5 to 7,
    // and none of them may be drawn by its font number instead of by its stored byte
    const wrong: string[] = [];
    for (const [set, column, fontNumber] of [['N', 0, 5], ['S', 2, 6], ['G', 6, 7]] as const) {
      const emu = new TDV2200Emulator(80, 25);
      emu.processData(encoder.encode(`\x1b%${set}${NATIONAL_POSITIONS}`));
      for (let at = 0; at < 16; at++) {
        const cell = emu.buffer.getCell(0, at);
        const picture = 0x100 + NATIONAL_STORE[at][column];
        const want = Array.from(font.glyphs.slice(picture * 16, picture * 16 + CELL_H));
        const source = cellGlyphSource(cell);
        if (cell.fontNumber !== fontNumber) wrong.push(`ESC % ${set} ${NATIONAL_POSITIONS[at]} font ${cell.fontNumber}`);
        if (dotsOf(renderer, source.code, source.font).join() !== want.join()) {
          wrong.push(`ESC % ${set} ${NATIONAL_POSITIONS[at]}`);
        }
      }
    }
    expect(wrong).toEqual([]);
  });
});
