/**
 * STX and ETX on the TDV 2200: STX puts the video off and the whole picture is blank, the screen
 * memory and the cursor kept; ETX shows it again. Measured on the TDV 2200/9 S firmware on
 * 23 December 2026 (case 3 of docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt in the
 * C# RetroTerm repository: control port 2 VOF set by STX, cleared by ETX). The drawing follows
 * the C renderer (src/c/shared/terminal/render.c draw_row and next_state): with the video off every
 * row is filled with the background, no character is drawn and the cursor is not shown.
 */
import { describe, it, expect, beforeEach, afterEach, vi } from 'vitest';
import { Terminal } from '../../shared/terminal/Terminal';
import { CanvasRenderer } from '../../shared/renderer/CanvasRenderer';

interface Drawn { glyphs: number; cursor: number; fills: string[] }

function watch(renderer: CanvasRenderer): Drawn {
  const drawn: Drawn = { glyphs: 0, cursor: 0, fills: [] };
  const font = renderer.bitmapFontRenderer!;
  vi.spyOn(font, 'drawCharacter').mockImplementation(() => { drawn.glyphs++; });
  const r = renderer as any;
  const cursorDraw = r.renderCursorWithCorrectDimensions.bind(r);
  r.renderCursorWithCorrectDimensions = (ctx: CanvasRenderingContext2D, c: unknown) => {
    drawn.cursor++;
    cursorDraw(ctx, c);
  };
  const ctx = r._ctx as CanvasRenderingContext2D;
  const fill = ctx.fillRect.bind(ctx);
  ctx.fillRect = (x: number, y: number, w: number, h: number) => {
    drawn.fills.push(String(ctx.fillStyle));
    fill(x, y, w, h);
  };
  return drawn;
}

describe('TDV 2200 STX blanks the drawn picture, ETX shows it again', () => {
  let container: HTMLElement;

  beforeEach(() => {
    container = document.createElement('div');
    container.style.width = '800px';
    container.style.height = '400px';
    document.body.appendChild(container);
    vi.stubGlobal('requestAnimationFrame', (cb: FrameRequestCallback) => { cb(0); return 0; });
  });

  afterEach(() => {
    vi.unstubAllGlobals();
    document.body.innerHTML = '';
  });

  function open(): { term: Terminal; renderer: CanvasRenderer } {
    const term = new Terminal({
      rows: 25, cols: 80, emulatorType: 'tdv2200', useBitmapFont: true,
      theme: { foreground: '#ffffff', background: '#000000', cursor: '#00ff00' },
    });
    term.open(container);
    const renderer = (term as any)._renderer as CanvasRenderer;
    (renderer as any)._cssFitApplied = true;
    return { term, renderer };
  }

  it('with the video on the text and the cursor are drawn', () => {
    const { term, renderer } = open();
    term.write('HELLO');
    const drawn = watch(renderer);
    (term as any).scheduleRender();
    expect(drawn.glyphs).toBeGreaterThan(0);
    expect(drawn.cursor).toBe(1);
    term.dispose();
  });

  it('after STX nothing but the background is drawn, and no cursor', () => {
    const { term, renderer } = open();
    term.write('HELLO\x02');
    const drawn = watch(renderer);
    (term as any).scheduleRender();
    expect(drawn.glyphs).toBe(0);
    expect(drawn.cursor).toBe(0);
    expect(drawn.fills.length).toBeGreaterThan(0);
    for (let i = 0; i < drawn.fills.length; i++) expect(drawn.fills[i]).toBe('#000000');
    term.dispose();
  });

  it('after ETX the same text is drawn again: the screen memory was kept', () => {
    const { term, renderer } = open();
    term.write('HELLO\x02\x03');
    const drawn = watch(renderer);
    (term as any).scheduleRender();
    expect(drawn.glyphs).toBe(5);
    expect(drawn.cursor).toBe(1);
    term.dispose();
  });

  it('the renderer alone: videoOn false blanks the frame', () => {
    const { term, renderer } = open();
    term.write('HELLO');
    const drawn = watch(renderer);
    renderer.videoOn = false;
    renderer.render((term as any)._emulator.buffer, (term as any)._emulator.cursor);
    expect(drawn.glyphs).toBe(0);
    expect(drawn.cursor).toBe(0);
    term.dispose();
  });
});
