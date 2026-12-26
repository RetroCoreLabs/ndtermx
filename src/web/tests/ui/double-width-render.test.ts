/**
 * A double-width row (ESC # 6, DECDWL) is drawn with each character two places wide: cell n begins
 * at place 2n, as cell_rect of the C renderer (src/c/shared/terminal/render.c), and so are its
 * background, the cursor and the place a mouse click lands on.
 */
import { describe, it, expect, beforeEach, afterEach, vi } from 'vitest';
import { Terminal, EmulatorType } from '../../shared/terminal/Terminal';
import { CanvasRenderer } from '../../shared/renderer/CanvasRenderer';

describe('a double-width row', () => {
  let container: HTMLElement;

  beforeEach(() => {
    container = document.createElement('div');
    document.body.appendChild(container);
    vi.stubGlobal('requestAnimationFrame', (cb: FrameRequestCallback) => { cb(0); return 0; });
  });

  afterEach(() => {
    vi.restoreAllMocks();
    vi.unstubAllGlobals();
    document.body.innerHTML = '';
  });

  function open(emulatorType: EmulatorType): { term: Terminal; renderer: CanvasRenderer } {
    const term = new Terminal({ rows: 25, cols: 80, emulatorType });
    term.open(container);
    const renderer = (term as any)._renderer as CanvasRenderer;
    (renderer as any)._cssFitApplied = true;
    return { term, renderer };
  }

  it.each([['tdv2200', false], ['tdv2200', true], ['vt100', false]] as [EmulatorType, boolean][])(
    '%s: the characters stand two places apart (only changed rows: %s)', (type, dirtyOnly) => {
      const { term, renderer } = open(type);
      term.write('AB\x1b#6\r\nCD');
      const cw = renderer.renderCellWidth;
      const drawn: string[] = [];
      vi.spyOn(renderer.bitmapFontRenderer!, 'drawCharacter').mockImplementation(
        (_ctx, code, _font, _attrs, x, _y, _fg, width) => {
          drawn.push(`${String.fromCharCode(code)} at ${x / cw} wide ${width / cw}`);
          return true;
        });
      const e = term.getEmulator();
      if (dirtyOnly) {
        const state = (renderer as any)._renderState;
        state.clearDirty();
        state.markRowDirty(0);
        renderer.renderDirty(e.buffer, e.cursor);
        expect(drawn).toEqual(['A at 0 wide 2', 'B at 2 wide 2']);
      } else {
        renderer.render(e.buffer, e.cursor);
        expect(drawn).toEqual(['A at 0 wide 2', 'B at 2 wide 2', 'C at 0 wide 1', 'D at 1 wide 1']);
      }
    });

  it('the cursor is two places wide there', () => {
    const { term, renderer } = open('tdv2200');
    term.write('AB\x1b#6');
    const cw = renderer.renderCellWidth;
    const fills: number[][] = [];
    const ctx = (renderer as any)._ctx as CanvasRenderingContext2D;
    ctx.fillRect = (x: number, _y: number, w: number) => { fills.push([x / cw, w / cw]); };
    const e = term.getEmulator();
    renderer.render(e.buffer, e.cursor);
    expect(fills[fills.length - 1]).toEqual([4, 2]);
  });

  it('a click finds the character under it', () => {
    const { term, renderer } = open('tdv2200');
    term.write('ABCD\x1b#6\r\nEFGH');
    const canvas = renderer.canvas;
    vi.spyOn(canvas, 'getBoundingClientRect').mockReturnValue(
      { left: 0, top: 0, width: canvas.width, height: canvas.height } as DOMRect);
    const click = (place: number, row: number): unknown => (term as any).pixelToCell({
      clientX: (place + 0.5) * renderer.renderCellWidth, clientY: (row + 0.5) * renderer.renderCellHeight,
    });
    expect(click(5, 0)).toEqual({ row: 0, col: 2 });
    expect(click(5, 1)).toEqual({ row: 1, col: 5 });
  });
});
