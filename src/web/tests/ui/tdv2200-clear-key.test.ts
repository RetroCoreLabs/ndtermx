/**
 * CTRL and CLEAR on the virtual keyboard of the TDV 2200: nothing goes to the host and the
 * terminal does its own CLEAR (lamps 1 to 3 out by the Clear Lamps set-up). Measured on the
 * TDV 2200/9 S firmware on 23 December 2026 (case 5 of
 * docs/spec/TDV1200/ROM/measured-open-cases-2026-12-23.txt in the C# RetroTerm repository); as
 * rt_vkeyboard_press in src/c/shared/terminal/vkeyboard.c and session.c of the C apps.
 */
import { describe, it, expect, afterEach } from 'vitest';
import { VirtualKeyboard } from '../../shared/keyboard/VirtualKeyboard';
import { Terminal } from '../../shared/terminal/Terminal';
import { TDVMessageLampState } from '../../shared/emulators/tdv/components/TDVMessageLEDs';

afterEach(() => { document.body.innerHTML = ''; });

function setUp(): { vk: VirtualKeyboard; term: Terminal; sent: string[]; container: HTMLElement } {
  const host = document.createElement('div');
  host.style.width = '800px';
  host.style.height = '400px';
  document.body.appendChild(host);
  const term = new Terminal({ rows: 25, cols: 80, emulatorType: 'tdv2200' });
  term.open(host);
  const sent: string[] = [];
  term.onKey((e) => { sent.push(e.key); });
  const container = document.createElement('div');
  document.body.appendChild(container);
  const vk = new VirtualKeyboard(container);
  vk.attachTerminal(term, 'test');
  return { vk, term, sent, container };
}
function click(container: HTMLElement, grid: string): void {
  container.querySelector(`[data-grid="${grid}"]`)!.dispatchEvent(new MouseEvent('mousedown'));
}
function lamp(term: Terminal, n: number): boolean {
  return (term as any)._emulator.messageLEDs.getState(n) !== TDVMessageLampState.Off;
}

describe('virtual keyboard CLEAR (F54) on the TDV 2200', () => {
  it('CLEAR alone sends ESC [ 58 _ and leaves the lamps', () => {
    const { vk, term, sent, container } = setUp();
    term.write('\x1b[1;2;3;4S');
    click(container, 'F54');
    expect(sent).toEqual(['\x1b[58_']);
    expect(lamp(term, 1)).toBe(true);
    vk.dispose();
    term.dispose();
  });

  it('CTRL and CLEAR sends nothing and puts lamps 1 to 3 out, lamp 4 stays', () => {
    const { vk, term, sent, container } = setUp();
    term.write('\x1b[1;2;3;4S');
    click(container, 'D0');
    click(container, 'F54');
    expect(sent).toEqual([]);
    expect([lamp(term, 1), lamp(term, 2), lamp(term, 3), lamp(term, 4)])
      .toEqual([false, false, false, true]);
    vk.dispose();
    term.dispose();
  });
});
