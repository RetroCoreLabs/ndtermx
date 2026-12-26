/**
 * The virtual keyboard against VirtualKeyboardPanel.axaml(.cs), TDV2200KeyVisualRegistry.cs and
 * TDV2200KeyLayout.cs of the C# emulator.
 */
import { describe, it, expect, beforeEach, afterEach } from 'vitest';
import { VirtualKeyboard } from '../../shared/keyboard/VirtualKeyboard';

let container: HTMLElement;
let vk: VirtualKeyboard;
let sent: string | null;

beforeEach(() => {
  container = document.createElement('div');
  document.body.appendChild(container);
  vk = new VirtualKeyboard(container);
  vk.attachTerminal({ _onKey: { fire: (e: { key: string }) => { sent = e.key; } } } as any, 'test');
});
afterEach(() => {
  vk.dispose();
  document.body.innerHTML = '';
});

function key(grid: string): Element {
  return container.querySelector(`[data-grid="${grid}"]`)!;
}
function press(grid: string, ...modifiers: string[]): string | null {
  for (const m of modifiers) key(m).dispatchEvent(new MouseEvent('mousedown'));
  sent = null;
  key(grid).dispatchEvent(new MouseEvent('mousedown'));
  return sent;
}
function texts(grid: string): string[] {
  return [...key(grid).querySelectorAll('text')].map((t) => t.textContent ?? '');
}

describe('VirtualKeyboard codes', () => {
  it.each([
    ['no', 'C10', [], '|'], ['no', 'C10', ['B99'], '\\'], ['sv', 'C10', [], '|'],
    ['no', 'C10', ['D0'], null],  // CTRL with a national letter
    ['us', 'A5', ['D0'], '\x00'], // CTRL with space
    ['us', 'E14', ['D0'], '\x7f'],
    ['us', 'C1', ['D0'], '\x01'], ['us', 'E1', ['D0'], '1'],
    ['no', 'A51', ['D0'], '0'], ['no', 'A53', ['B99'], '.'],
  ])('%s %s with %j', (language, grid, modifiers, code) => {
    vk.setLanguage(language as any);
    expect(press(grid as string, ...(modifiers as string[]))).toBe(code);
  });
});

it.each([
  ['G0', 20, 0, 60, 60], ['G1', 85, 0, 60, 60], ['G13', 865, 0, 60, 60], ['G14', 930, 0, 88, 60],
  ['F47', 1074, 65, 60, 60], ['E0', 20, 130, 88, 60], ['E1', 113, 130, 60, 60],
  ['E14', 958, 130, 60, 60], ['D12', 865, 195, 60, 60], ['D13', 930, 195, 88, 60],
  ['C0', 85, 260, 76, 60], ['C1', 166, 260, 60, 60], ['C12', 881, 260, 72, 60],
  ['C13', 958, 260, 60, 123], ['B99', 20, 325, 106, 60], ['B0', 131, 325, 60, 60],
  ['B11', 846, 325, 106, 60], ['B54', 1509, 325, 60, 125], ['A5', 261, 390, 515, 60],
  ['A51', 1314, 390, 125, 60], ['A53', 1444, 390, 60, 60],
])('%s is at %i, %i, size %i x %i', (grid, x, y, w, h) => {
  const rect = key(grid).querySelector('rect')!;
  expect(['x', 'y', 'width', 'height'].map((a) => Math.round(Number(rect.getAttribute(a)))))
    .toEqual([x, y, w, h]);
});

describe('VirtualKeyboard texts', () => {
  it.each([
    ['E47', ['>>', '<<']], ['E49', ['><', '<>']], ['F47', ['-', 'TAB', '+']],
    ['F48', ['...)', '(...']], ['F49', ['aaa', 'aaa']], ['E14', ['a']],
    ['B54', ['E', 'N', 'T', 'E', 'R']], ['F52', ['F2', 'SI']], ['F53', ['F3', 'SO']],
    ['F54', ['F4', 'CLEAR']], ['E51', ['F5', '000']], ['E54', ['F8', '+']],
  ])('%s', (grid, want) => {
    expect(texts(grid)).toEqual(want);
  });

  it('keeps the shifted text above the plain one when the language changes', () => {
    const fresh = document.createElement('div');
    const other = new VirtualKeyboard(fresh);
    for (const language of ['us', 'de', 'fr', 'sv', 'no'] as const) {
      vk.setLanguage(language);
      other.setLanguage(language);
      other.setLayout('compact');
      other.setLayout('full');
      for (const g of fresh.querySelectorAll('[data-grid]')) {
        const grid = g.getAttribute('data-grid')!;
        expect([grid, language, ...texts(grid)]).toEqual(
          [grid, language, ...[...g.querySelectorAll('text')].map((t) => t.textContent)]);
      }
    }
  });
});

it('has the lamps EXP APP BSY MSG inside the drawing', () => {
  vk.updateLEDs(false, true, false);
  const lamps = [...container.querySelectorAll('.retroterm-led')];
  expect(lamps.map((l) => l.querySelector('text')!.textContent))
    .toEqual(['L1 EXP', 'L2 APP', 'L3 BSY', 'L4 MSG']);
  expect(lamps.map((l) => l.querySelector('circle')!.getAttribute('fill')))
    .toEqual(['#333333', '#333333', '#333333', '#00ff00']);
  for (const l of lamps) expect(Number(l.querySelector('circle')!.getAttribute('cy'))).toBeGreaterThan(0);
  vk.updateLEDs(true, false, false);
  expect(container.querySelectorAll('.retroterm-led circle')[3].getAttribute('fill')).toBe('#333333');
});
