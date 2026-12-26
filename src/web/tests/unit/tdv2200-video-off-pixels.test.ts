/**
 * STX and ETX on the TDV 2200, read from real pixels: the renderer draws onto a node-canvas canvas
 * (the canvas package, a real 2D context) and the test reads the picture back with getImageData.
 * After HELLO and STX every pixel is the background; after ETX the ink of HELLO is back. Measured
 * on the TDV 2200/9 S firmware on 23 December 2026 (case 3 of
 * docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt in the C# RetroTerm repository).
 * The renderer is given the emulator's videoOn here, as Terminal does; that hand-over is
 * tested in src/web/tests/ui/tdv2200-video-off-render.test.ts.
 */
import { describe, it, expect, beforeAll, afterAll } from 'vitest';
import { createCanvas } from 'canvas';
import { TDV2200Emulator } from '../../shared/emulators/tdv/TDV2200Emulator';
import { CanvasRenderer } from '../../shared/renderer/CanvasRenderer';

const saved: Record<string, unknown> = {};
const names = ['document', 'window', 'ResizeObserver', 'requestAnimationFrame'];

beforeAll(() => {
  for (let i = 0; i < names.length; i++) saved[names[i]] = (globalThis as any)[names[i]];
  (globalThis as any).document = {
    createElement: () => Object.assign(createCanvas(1, 1), { style: {}, className: '', tabIndex: 0 }),
  };
  (globalThis as any).window = { setInterval: () => 0, clearInterval: () => {}, devicePixelRatio: 1 };
  (globalThis as any).ResizeObserver = class { observe(): void {} disconnect(): void {} };
  (globalThis as any).requestAnimationFrame = () => 0;
});

afterAll(() => {
  for (let i = 0; i < names.length; i++) (globalThis as any)[names[i]] = saved[names[i]];
});

const background = [0x00, 0x19, 0x11];

/** The picture after the bytes: the number of pixels that are not the background colour. */
function inkAfter(text: string): { ink: number; pixels: number } {
  const container = { clientWidth: 640, clientHeight: 350, appendChild() {} } as unknown as HTMLElement;
  const emulator = new TDV2200Emulator(80, 25);
  const renderer = new CanvasRenderer(container, 80, 25,
    { foreground: '#00ff88', background: '#001911', cursor: '#00ff88' });
  renderer.setUseBitmapFont(true, 'tdv2200');
  emulator.processData(Uint8Array.from(Buffer.from(text, 'latin1')));
  renderer.videoOn = emulator.videoOn;
  renderer.render(emulator.buffer, emulator.cursor);
  const canvas = (renderer as any)._canvas;
  const data: Uint8ClampedArray = canvas.getContext('2d').getImageData(0, 0, canvas.width, canvas.height).data;
  let ink = 0;
  for (let i = 0; i < data.length; i += 4) {
    if (data[i] !== background[0] || data[i + 1] !== background[1] || data[i + 2] !== background[2]) ink++;
  }
  return { ink, pixels: data.length / 4 };
}

describe('TDV 2200 STX and ETX, real pixels', () => {
  it('HELLO is drawn: there is ink', () => {
    expect(inkAfter('HELLO').ink).toBeGreaterThan(0);
  });

  it('after HELLO and STX every pixel is the background', () => {
    const { ink, pixels } = inkAfter('HELLO\x02');
    expect(pixels).toBeGreaterThan(0);
    expect(ink).toBe(0);
  });

  it('after ETX the same ink is back: the screen memory was kept', () => {
    expect(inkAfter('HELLO\x02\x03').ink).toBe(inkAfter('HELLO').ink);
  });
});
