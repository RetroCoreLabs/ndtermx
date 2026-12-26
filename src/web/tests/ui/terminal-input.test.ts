/**
 * UI tests for Terminal keyboard input handling.
 * Verifies key events fire correct callbacks with correct sequences.
 * Runs in happy-dom environment.
 */
import { describe, it, expect, beforeEach, afterEach } from 'vitest';
import { Terminal } from '../../shared/terminal/Terminal';

describe('Terminal input', () => {
  let container: HTMLElement;
  let term: Terminal;

  beforeEach(() => {
    container = document.createElement('div');
    container.style.width = '800px';
    container.style.height = '400px';
    document.body.appendChild(container);
    term = new Terminal({ rows: 24, cols: 80 });
    term.open(container);
  });

  afterEach(() => {
    term.dispose();
    document.body.innerHTML = '';
  });

  function fireKeyDown(key: string, opts?: Partial<KeyboardEventInit>): void {
    const canvas = container.querySelector('canvas')!;
    const event = new KeyboardEvent('keydown', { key, bubbles: true, ...opts });
    canvas.dispatchEvent(event);
  }

  function fireKeyPress(key: string): void {
    const canvas = container.querySelector('canvas')!;
    const event = new KeyboardEvent('keypress', { key, bubbles: true });
    canvas.dispatchEvent(event);
  }

  it('should fire onKey for Enter', () => {
    let received: string | null = null;
    term.onKey((ev) => { received = ev.key; });

    fireKeyDown('Enter');
    expect(received).toBe('\r');
  });

  it('should fire onKey for Escape', () => {
    let received: string | null = null;
    term.onKey((ev) => { received = ev.key; });

    fireKeyDown('Escape');
    expect(received).toBe('\x1b');
  });

  it('should fire onKey for arrow keys', () => {
    const keys: string[] = [];
    term.onKey((ev) => { keys.push(ev.key); });

    fireKeyDown('ArrowUp');
    fireKeyDown('ArrowDown');
    fireKeyDown('ArrowRight');
    fireKeyDown('ArrowLeft');

    expect(keys).toEqual(['\x1b[A', '\x1b[B', '\x1b[C', '\x1b[D']);
  });

  it('should fire onKey for function keys', () => {
    const keys: string[] = [];
    term.onKey((ev) => { keys.push(ev.key); });

    fireKeyDown('F1');
    fireKeyDown('F5');
    fireKeyDown('F12');

    expect(keys[0]).toBe('\x1bOP');
    expect(keys[1]).toBe('\x1b[15~');
    expect(keys[2]).toBe('\x1b[24~');
  });

  it('should fire onKey for Ctrl+C', () => {
    let received: string | null = null;
    term.onKey((ev) => { received = ev.key; });

    fireKeyDown('c', { ctrlKey: true });
    expect(received).toBe('\x03');
  });

  it('should fire onKey for Backspace', () => {
    let received: string | null = null;
    term.onKey((ev) => { received = ev.key; });

    fireKeyDown('Backspace');
    expect(received).toBe('\x08');
  });

  // KeyboardMapper.cs of the C# emulator: MapUniversalControl and VT100KeyboardMapper
  it.each([
    [' ', { ctrlKey: true }, '\x00'], ['Backspace', { ctrlKey: true }, '\x00'],
    ['6', { ctrlKey: true }, '\x1e'], ['^', { ctrlKey: true, shiftKey: true, code: 'Digit6' }, '\x1e'],
    ['F13', {}, '\x1b[25~'], ['ArrowUp', { ctrlKey: true }, '\x1b[1;5A'],
  ])('should send the C# code of %s with %o', (key, opts, code) => {
    let received: string | null = null;
    term.onKey((ev) => { received = ev.key; });
    fireKeyDown(key as string, opts as KeyboardEventInit);
    expect(received).toBe(code);
  });

  it('should send SS3 codes for the pad with application keypad', () => {
    const keys: string[] = [];
    term.onKey((ev) => { keys.push(ev.key); });
    fireKeyDown('7', { code: 'Numpad7' });
    term.write('\x1b=');
    fireKeyDown('7', { code: 'Numpad7' });
    fireKeyDown('Enter', { code: 'NumpadEnter' });
    fireKeyDown('7', { code: 'Digit7' });
    expect(keys).toEqual(['7', '\x1bOw', '\x1bOM', '7']);
  });

  it('should send national characters as 7-bit codes on a TDV2200', () => {
    const keys: string[] = [];
    term.setEmulatorType('tdv2200');
    term.setKeyboardLanguage('no');
    term.onKey((ev) => { keys.push(ev.key); });
    fireKeyDown('\u00f8');
    fireKeyDown('\u00c5');
    fireKeyDown('a');
    expect(keys).toEqual(['|', ']', 'a']);
  });

  it('should send the string of a PUSH key with ALT on a TDV2200', () => {
    const keys: string[] = [];
    term.setEmulatorType('tdv2200');
    (term.getEmulator() as any).programPushKey(2, 'two');
    term.onKey((ev) => { keys.push(ev.key); });
    fireKeyDown('F2', { altKey: true });
    fireKeyDown('F3', { altKey: true });
    expect(keys).toEqual(['two']);
  });

  it('should send simple codes on a TDV2200 in 2115 mode', () => {
    // PC PageUp is D47 (src/shared/spec/tdv2200/pc-keymap.json): 1B 5B 32 38 5F in state B, 06 in
    // state A (keys.json, D47, plain)
    const keys: string[] = [];
    term.setEmulatorType('tdv2200');
    term.onKey((ev) => { keys.push(ev.key); });
    fireKeyDown('PageUp');
    term.write('\x1b[?40h');
    fireKeyDown('PageUp');
    expect(keys).toEqual(['\x1b[28_', '\x06']);
  });

  it('should send nothing for PC F1 (P1, no string) on a TDV2200, in both states', () => {
    // src/shared/spec/tdv2200/pc-keymap.json: PC F1 is P1 (G1); keys.json G1: nothing, states A and
    // B. Before, the empty PUSH key fell through to the VT100 code ESC O P.
    const keys: string[] = [];
    term.setEmulatorType('tdv2200');
    term.onKey((ev) => { keys.push(ev.key); });
    fireKeyDown('F1');
    term.write('\x1b[?40h');
    fireKeyDown('F1');
    expect(keys).toEqual([]);
  });

  it('should fire onKey for Tab', () => {
    let received: string | null = null;
    term.onKey((ev) => { received = ev.key; });

    fireKeyDown('Tab');
    expect(received).toBe('\t');
  });

  it('should fire onKey for regular character via keypress', () => {
    let received: string | null = null;
    term.onKey((ev) => { received = ev.key; });

    fireKeyPress('a');
    expect(received).toBe('a');
  });

  it('should provide domEvent in onKey callback', () => {
    let domEvent: KeyboardEvent | null = null;
    term.onKey((ev) => { domEvent = ev.domEvent; });

    fireKeyDown('Enter');
    expect(domEvent).not.toBeNull();
    expect(domEvent!.key).toBe('Enter');
  });

  it('should allow disposing onKey subscription', () => {
    let count = 0;
    const disposable = term.onKey(() => { count++; });

    fireKeyDown('Enter');
    expect(count).toBe(1);

    disposable.dispose();
    fireKeyDown('Enter');
    expect(count).toBe(1);
  });

  it('should fire onKey for navigation keys', () => {
    const keys: string[] = [];
    term.onKey((ev) => { keys.push(ev.key); });

    fireKeyDown('Home');
    fireKeyDown('End');
    fireKeyDown('PageUp');
    fireKeyDown('PageDown');
    fireKeyDown('Insert');
    fireKeyDown('Delete');

    expect(keys).toEqual([
      '\x1b[H', '\x1b[F',
      '\x1b[5~', '\x1b[6~',
      '\x1b[2~', '\x1b[3~',
    ]);
  });
});
