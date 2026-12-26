/**
 * Main Terminal class — xterm.js-compatible API surface.
 *
 * Usage:
 *   const term = new Terminal({ rows: 24, cols: 80 });
 *   term.open(document.getElementById('container'));
 *   term.write('Hello, World!');
 *   term.onKey(ev => ws.send(ev.key));
 *
 * Supports runtime emulator switching:
 *   term.setEmulatorType('tdv2200');
 */

import { TerminalEmulatorBase } from '../emulators/TerminalEmulatorBase';
import { TDVEmulatorBase } from '../emulators/tdv/TDVEmulatorBase';
import { TDV2215Emulator } from '../emulators/tdv/TDV2215Emulator';
import { TDV2200Emulator } from '../emulators/tdv/TDV2200Emulator';
import { ND1200Emulator } from '../emulators/tdv/ND1200Emulator';
import { CanvasRenderer } from '../renderer/CanvasRenderer';
import type { TerminalOptions, TerminalTheme } from './TerminalOptions';
import { Themes } from './TerminalOptions';
import type { IDisposable } from './Disposable';
import { EventEmitter, toDisposable } from './Disposable';
import { BellHandler } from '../features/BellHandler';
import { SelectionManager } from '../features/SelectionManager';
import { ClipboardManager } from '../features/ClipboardManager';
import { ScrollbackSearch } from '../features/ScrollbackSearch';
import { TDV2200KeyRegistry } from '../keyboard/TDV2200KeyRegistry';
import { TDVKeyboardMapper } from '../keyboard/TDVKeyboardMapper';
import { parseAltKeys } from '../keyboard/AltKeymap';
import {
  VT100KeyboardMapper, KeyModifiers, TerminalModes, VK_PAD_ENTER, domKeyToVK, domModifiersToFlags,
  mapUniversalControl,
} from '../keyboard/KeyboardMapper';

export type EmulatorType = 'vt100' | 'tdv2215' | 'tdv2200' | 'nd1200';

/** The types with the TDV keyboard and its national letters. */
function isTDVType(type: EmulatorType): boolean { return type !== 'vt100'; }

export class Terminal {
  private _options: TerminalOptions;
  private _emulator: TerminalEmulatorBase;
  private _renderer: CanvasRenderer | null = null;
  private _container: HTMLElement | null = null;
  private _cols: number;
  private _rows: number;
  private _emulatorType: EmulatorType;
  private _disposed: boolean = false;

  // Scrollback
  private _scrollOffset: number = 0;
  private _pixelScrollAccumulator: number = 0;

  // Features
  private _bellHandler: BellHandler;
  private _selectionManager: SelectionManager;
  private _clipboardManager: ClipboardManager;
  private _scrollbackSearch: ScrollbackSearch;
  private _tdvKeyboardMapper: TDVKeyboardMapper;
  private readonly _vt100KeyboardMapper = new VT100KeyboardMapper();

  // Events
  private readonly _onKey = new EventEmitter<{ key: string; domEvent: KeyboardEvent }>();
  private readonly _onData = new EventEmitter<Uint8Array>();
  private readonly _onBell = new EventEmitter<void>();
  private readonly _onPrint = new EventEmitter<Uint8Array>();
  private readonly _onTitleChange = new EventEmitter<string>();
  private _renderFrameId: number = 0;

  constructor(opts?: Partial<TerminalOptions>) {
    this._options = {
      cols: opts?.cols ?? 80,
      rows: opts?.rows ?? 24,
      scrollback: opts?.scrollback ?? 10000,
      fontFamily: opts?.fontFamily ?? 'monospace',
      fontSize: opts?.fontSize ?? 16,
      theme: opts?.theme ?? Themes.green,
      cursorStyle: opts?.cursorStyle ?? 'block',
      cursorBlink: opts?.cursorBlink ?? true,
      emulatorType: opts?.emulatorType ?? 'vt100',
      useBitmapFont: opts?.useBitmapFont,
      bellVolume: opts?.bellVolume,
      bellFrequency: opts?.bellFrequency,
      bellDuration: opts?.bellDuration,
    };

    this._cols = this._options.cols!;
    this._rows = this._options.rows!;
    this._emulatorType = this._options.emulatorType as EmulatorType ?? 'vt100';

    // Initialize features
    this._bellHandler = new BellHandler({
      volume: this._options.bellVolume ?? 0.3,
      frequency: this._options.bellFrequency ?? 800,
      duration: this._options.bellDuration ?? 100,
    });
    this._selectionManager = new SelectionManager();
    this._clipboardManager = new ClipboardManager();
    this._scrollbackSearch = new ScrollbackSearch();
    this._tdvKeyboardMapper = new TDVKeyboardMapper();
    if (this._options.altKeys) this.setAltKeys(this._options.altKeys);

    // Wire selection change to re-render
    this._selectionManager.onChange = () => {
      this.scheduleRender();
    };

    // Wire search results to re-render
    this._scrollbackSearch.onResults = () => {
      this.scheduleRender();
    };

    // Create emulator
    this._emulator = this.createEmulator(this._emulatorType);
    this.wireEmulatorEvents();
  }

  // --- xterm.js-compatible properties ---

  get element(): HTMLElement | null { return this._container; }
  get rows(): number { return this._rows; }
  get cols(): number { return this._cols; }
  get options(): TerminalOptions {
    // Return a Proxy so that property-level assignment (e.g. term.options.fontSize = 20)
    // triggers the same update logic as the bulk setter, matching xterm.js behaviour.
    const self = this;
    return new Proxy(this._options, {
      set(target, prop: string, value: unknown): boolean {
        (target as any)[prop] = value;
        switch (prop) {
          case 'theme':
            if (self._renderer && value) {
              self._renderer.setTheme(value as TerminalTheme);
              self.scheduleRender();
            }
            break;
          case 'fontFamily':
          case 'fontSize':
            // Bitmap fonts are fixed per emulator — store value silently (no-op render)
            break;
          case 'bellVolume':
            self._bellHandler.setOptions({ volume: value as number });
            break;
          case 'bellFrequency':
            self._bellHandler.setOptions({ frequency: value as number });
            break;
          case 'bellDuration':
            self._bellHandler.setOptions({ duration: value as number });
            break;
          case 'altKeys':
            self.setAltKeys((value as Record<string, string>) ?? {});
            break;
        }
        return true;
      }
    });
  }
  set options(opts: TerminalOptions) {
    // Bulk setter for backward compatibility
    if (opts.theme && this._renderer) {
      this._renderer.setTheme(opts.theme);
      this._options.theme = opts.theme;
      this.scheduleRender();
    }
    if (opts.fontFamily !== undefined) {
      this._options.fontFamily = opts.fontFamily;
    }
    if (opts.fontSize !== undefined) {
      this._options.fontSize = opts.fontSize;
    }
    if (opts.bellVolume !== undefined) {
      this._options.bellVolume = opts.bellVolume;
      this._bellHandler.setOptions({ volume: opts.bellVolume });
    }
    if (opts.bellFrequency !== undefined) {
      this._options.bellFrequency = opts.bellFrequency;
      this._bellHandler.setOptions({ frequency: opts.bellFrequency });
    }
    if (opts.bellDuration !== undefined) {
      this._options.bellDuration = opts.bellDuration;
      this._bellHandler.setOptions({ duration: opts.bellDuration });
    }
    if (opts.altKeys !== undefined) {
      this.setAltKeys(opts.altKeys);
    }
  }

  /**
   * Give TDV Alt keys other TDV keys, as the settings of ndtermx and the board do:
   * { 'alt.H': 'G53', 'alt.S': 'none' }. Replaces all earlier ones; {} gives back the map of
   * src/shared/spec/tdv2200/pc-keymap.json. Returns the names that were not taken (unknown key or
   * value).
   */
  setAltKeys(altKeys: Record<string, string>): string[] {
    const rejected: string[] = [];
    this._tdvKeyboardMapper.altKeys = parseAltKeys(altKeys, rejected);
    this._options.altKeys = { ...altKeys };
    return rejected;
  }

  // --- Feature accessors ---

  /** Get the selection manager (for external selection queries) */
  get selectionManager(): SelectionManager { return this._selectionManager; }

  /** Get the scrollback search (for external search control) */
  get searchManager(): ScrollbackSearch { return this._scrollbackSearch; }

  /** Get the bell handler */
  get bellHandler(): BellHandler { return this._bellHandler; }

  // --- Lifecycle ---

  /** Mount the terminal into a DOM container */
  open(container: HTMLElement): void {
    if (this._disposed) throw new Error('Terminal is disposed');
    this._container = container;

    // Create renderer
    this._renderer = new CanvasRenderer(
      container,
      this._cols,
      this._rows,
      this._options.theme ?? Themes.green,
      this._options.fontFamily,
      this._options.fontSize,
    );

    // All emulators use bitmap fonts
    this._renderer.setUseBitmapFont(true, this._emulatorType);

    // If CSS fit couldn't be applied yet (container has zero dimensions),
    // the first render will be skipped. Re-trigger when fit is ready.
    this._renderer.onFitReady = () => this.scheduleRender();

    // Set up keyboard handler
    this._renderer.canvas.addEventListener('keydown', this.handleKeyDown);
    this._renderer.canvas.addEventListener('keypress', this.handleKeyPress);

    // Set up mouse handlers for selection
    this._renderer.canvas.addEventListener('mousedown', this.handleMouseDown);
    this._renderer.canvas.addEventListener('mousemove', this.handleMouseMove);
    this._renderer.canvas.addEventListener('mouseup', this.handleMouseUp);
    this._renderer.canvas.addEventListener('contextmenu', this.handleContextMenu);

    // Set up wheel handler for scrollback
    this._renderer.canvas.addEventListener('wheel', this.handleWheel, { passive: false });

    // Initial render
    this.scheduleRender();
  }

  /** Write data followed by CRLF (xterm.js compatible) */
  writeln(data: string): void {
    this.write(data + '\r\n');
  }

  /** Write data to the terminal (output from host) */
  write(data: string | Uint8Array): void {
    if (this._disposed) return;
    this._scrollOffset = 0;
    if (typeof data === 'string') {
      const bytes = new Uint8Array(data.length);
      for (let i = 0; i < data.length; i++) {
        bytes[i] = data.charCodeAt(i);
      }
      this._emulator.processData(bytes);
    } else {
      this._emulator.processData(data);
    }
    this.scheduleRender();
  }

  /** Register a key handler (xterm.js compatible) */
  /**
   * CTRL and the CLEAR key of the TDV 2200: the terminal's own CLEAR, nothing is sent to the host
   * (TDV2200Emulator.clearKey). Other emulators have no such key and nothing happens.
   */
  pressClearKey(): void {
    if (this._emulator instanceof TDV2200Emulator) {
      this._emulator.clearKey();
      this.scheduleRender();
    }
  }

  onKey(handler: (ev: { key: string; domEvent: KeyboardEvent }) => void): IDisposable {
    return this._onKey.on(handler);
  }

  /** Register a binary data handler (for DA/DSR responses) */
  onData(handler: (data: Uint8Array) => void): IDisposable {
    return this._onData.on(handler);
  }

  /** Register a bell handler */
  onBell(handler: () => void): IDisposable {
    return this._onBell.on(handler);
  }

  /**
   * The bytes the TDV 2200 sends to its printer: print screen (CSI i), the relay (CSI 5 i) and
   * Printer Mode Log. While a handler is registered the printer takes every byte; with none it
   * takes nothing and the terminal reads no host bytes until the CLEAR key, as the real one waits
   * on its printer (TDV2200Emulator.printer). The other emulators have no printer.
   */
  onPrint(handler: (data: Uint8Array) => void): IDisposable {
    return this._onPrint.on(handler);
  }

  /** Register a title change handler */
  onTitleChange(handler: (title: string) => void): IDisposable {
    return this._onTitleChange.on(handler);
  }

  /** Refresh a range of rows (triggers re-render) */
  refresh(_start: number, _end: number): void {
    this.scheduleRender();
  }

  /** Resize the terminal */
  resize(cols: number, rows: number): void {
    this._cols = cols;
    this._rows = rows;
    this._emulator.resize(cols, rows);
    if (this._renderer) {
      this._renderer.resize(cols, rows);
    }
    this.scheduleRender();
  }

  /** Focus the terminal */
  focus(): void {
    if (this._renderer) {
      this._renderer.canvas.focus();
    }
  }

  /** Clean up the terminal */
  dispose(): void {
    if (this._disposed) return;
    this._disposed = true;

    if (this._renderFrameId) {
      cancelAnimationFrame(this._renderFrameId);
    }
    if (this._renderer) {
      this._renderer.canvas.removeEventListener('keydown', this.handleKeyDown);
      this._renderer.canvas.removeEventListener('keypress', this.handleKeyPress);
      this._renderer.canvas.removeEventListener('mousedown', this.handleMouseDown);
      this._renderer.canvas.removeEventListener('mousemove', this.handleMouseMove);
      this._renderer.canvas.removeEventListener('mouseup', this.handleMouseUp);
      this._renderer.canvas.removeEventListener('contextmenu', this.handleContextMenu);
      this._renderer.canvas.removeEventListener('wheel', this.handleWheel);
      this._renderer.dispose();
      this._renderer = null;
    }
    this._bellHandler.dispose();
    this._onKey.clear();
    this._onData.clear();
    this._onBell.clear();
    this._onPrint.clear();
    this._onTitleChange.clear();
    this._container = null;
  }

  /** xterm.js-compatible addon loading — calls activate() if present */
  loadAddon(addon: any): void {
    if (addon && typeof addon.activate === 'function') {
      addon.activate(this);
    }
  }

  /** No-op compatibility with xterm.js WebGL */
  clearTextureAtlas(): void {
    // No-op
  }

  // --- RetroTerm extensions ---

  /** Switch emulator type at runtime */
  setEmulatorType(type: EmulatorType): void {
    if (type === this._emulatorType) return;
    this._emulatorType = type;
    this._emulator = this.createEmulator(type);
    this.wireEmulatorEvents();
    if (this._renderer) {
      this._renderer.setUseBitmapFont(true, type);
    }
    this.scheduleRender();
  }

  /** Get the current emulator instance */
  getEmulator(): TerminalEmulatorBase {
    return this._emulator;
  }

  /** Get the current emulator type */
  getEmulatorType(): EmulatorType {
    return this._emulatorType;
  }

  /** Set the keyboard language for ISO 646 character remapping */
  setKeyboardLanguage(language: string): void {
    this._tdvKeyboardMapper.language = language as any;
  }

  /** Get the renderer (for FitAddon and external use) */
  getRenderer(): CanvasRenderer | null {
    return this._renderer;
  }

  /** Set a callback fired after every canvas render completes.
   *  Use this to force browser repaints in hostile CSS environments. */
  set onRender(cb: (() => void) | null) {
    if (this._renderer) this._renderer.onRender = cb;
  }

  /** Get selected text, if any */
  getSelectedText(): string {
    return this._selectionManager.getSelectedText(this._emulator.buffer, this._cols, this._scrollOffset);
  }

  /** Check if a selection exists */
  hasSelection(): boolean {
    return this._selectionManager.hasSelection;
  }

  /** Clear any active selection */
  clearSelection(): void {
    this._selectionManager.clearSelection();
  }

  /** Search the terminal buffer for a term */
  search(term: string, options?: { caseSensitive?: boolean; regex?: boolean; wrapAround?: boolean }): number {
    this._scrollbackSearch.search(this._emulator.buffer, this._cols, this._rows, term, options);
    return this._scrollbackSearch.matchCount;
  }

  /** Find next search match */
  findNext(): void {
    this._scrollbackSearch.findNext();
  }

  /** Find previous search match */
  findPrevious(): void {
    this._scrollbackSearch.findPrevious();
  }

  /** Clear search results */
  clearSearch(): void {
    this._scrollbackSearch.clear();
  }

  // --- Scrollback ---

  /** Current scroll offset (0 = bottom/live, positive = scrolled up) */
  get scrollOffset(): number { return this._scrollOffset; }

  /** Scroll to a specific offset (0 = bottom) */
  scrollTo(offset: number): void {
    const maxOffset = this._emulator.buffer.scrollbackLineCount;
    this._scrollOffset = Math.max(0, Math.min(maxOffset, offset));
    this.scheduleRender();
  }

  /** Scroll to the bottom (live view) */
  scrollToBottom(): void {
    this._scrollOffset = 0;
    this.scheduleRender();
  }

  // --- Internal ---

  private createEmulator(type: EmulatorType): TerminalEmulatorBase {
    switch (type) {
      case 'tdv2215':
        return new TDV2215Emulator(this._cols, this._rows);
      case 'tdv2200':
        return new TDV2200Emulator(this._cols, this._rows);
      case 'nd1200':
        return new ND1200Emulator(this._cols, this._rows);
      case 'vt100':
      default:
        return new TerminalEmulatorBase(this._cols, this._rows, this._options.scrollback);
    }
  }

  private wireEmulatorEvents(): void {
    const emulator = this._emulator;
    this._tdvKeyboardMapper.pushKeyString = emulator instanceof TDVEmulatorBase
      ? (keyNumber) => emulator.pushKeys.getKeySequence(keyNumber) || null
      : null;
    this._emulator.onDataToSend.on((data) => {
      this._onData.fire(data);
    });
    this._emulator.onBell.on(() => {
      this._bellHandler.ring();
      this._onBell.fire();
    });
    this._emulator.onTitleChanged.on((title) => {
      this._onTitleChange.fire(title);
    });
    this._emulator.onInvalidated.on(() => {
      this.scheduleRender();
    });
    if (emulator instanceof TDV2200Emulator) {
      emulator.printer = (data) => {
        if (this._onPrint.count === 0) return false;
        this._onPrint.fire(data.slice());
        return true;
      };
    }
  }

  private scheduleRender(): void {
    if (this._renderFrameId || !this._renderer) return;
    this._renderFrameId = requestAnimationFrame(() => {
      this._renderFrameId = 0;
      if (this._renderer) {
        this._renderer.syncCharacterSetVariant(this._emulator.characterSetVariant);
        this._renderer.invalidate();
        // STX and ETX on the TDV 2200 put its video off and on; the other emulators have no such switch
        this._renderer.videoOn = this._emulator instanceof TDV2200Emulator ? this._emulator.videoOn : true;
        this._renderer.render(
          this._emulator.buffer,
          this._emulator.cursor,
          this._selectionManager,
          this._scrollbackSearch,
          this._scrollOffset,
        );
      }
    });
  }

  private handleKeyDown = (ev: KeyboardEvent): void => {
    // Ctrl+Shift+C — copy selection
    if (ev.ctrlKey && ev.shiftKey && ev.key === 'C') {
      if (this._selectionManager.hasSelection) {
        const text = this.getSelectedText();
        if (text) {
          this._clipboardManager.copyText(text);
        }
        ev.preventDefault();
        return;
      }
    }

    // Ctrl+Shift+V — paste
    if (ev.ctrlKey && ev.shiftKey && ev.key === 'V') {
      this._clipboardManager.readText().then((text) => {
        if (text) {
          this._onKey.fire({ key: text, domEvent: ev });
        }
      });
      ev.preventDefault();
      return;
    }

    // Ctrl+Shift+F — search (toggle)
    if (ev.ctrlKey && ev.shiftKey && ev.key === 'F') {
      ev.preventDefault();
      return;
    }

    // Build escape sequence from key event
    const key = this.mapKeyToSequence(ev);
    if (key) {
      ev.preventDefault();
      // Clear selection on typing
      if (this._selectionManager.hasSelection) {
        this._selectionManager.clearSelection();
      }
      this._onKey.fire({ key, domEvent: ev });
    }
  };

  private handleKeyPress = (ev: KeyboardEvent): void => {
    // For regular character input (not handled by keydown)
    if (ev.key.length === 1 && !ev.ctrlKey && !ev.altKey && !ev.metaKey) {
      ev.preventDefault();
      // Apply ISO 646 national character remapping for TDV modes
      let key = ev.key;
      if (isTDVType(this._emulatorType)) {
        key = this._tdvKeyboardMapper.remapCharacter(key);
      }
      this._onKey.fire({ key, domEvent: ev });
    }
  };

  // --- Mouse handlers for selection ---

  private pixelToCell(ev: MouseEvent): { row: number; col: number } {
    if (!this._renderer) return { row: 0, col: 0 };
    const canvas = this._renderer.canvas;
    const rect = canvas.getBoundingClientRect();
    const scaleX = canvas.width / rect.width;
    const scaleY = canvas.height / rect.height;
    const x = (ev.clientX - rect.left) * scaleX;
    const y = (ev.clientY - rect.top) * scaleY;
    const row = Math.min(Math.max(0, Math.floor(y / this._renderer.renderCellHeight)), this._rows - 1);
    const cellWidth = this._renderer.cellWidthOfRow(this._emulator.buffer, row, this._scrollOffset);
    const col = Math.min(Math.max(0, Math.floor(x / cellWidth)), this._cols - 1);
    return { row, col };
  }

  private handleMouseDown = (ev: MouseEvent): void => {
    if (ev.button !== 0) return;
    const { row, col } = this.pixelToCell(ev);
    this._selectionManager.startSelection(row, col, ev.altKey);
  };

  private handleMouseMove = (ev: MouseEvent): void => {
    if (!(ev.buttons & 1)) return;
    const { row, col } = this.pixelToCell(ev);
    this._selectionManager.updateSelection(row, col);
  };

  private handleMouseUp = (_ev: MouseEvent): void => {
    this._selectionManager.endSelection();
  };

  /** Right-click: copy selection if any, otherwise paste from clipboard */
  private handleContextMenu = (ev: MouseEvent): void => {
    ev.preventDefault();
    if (this._selectionManager.hasSelection) {
      const text = this.getSelectedText();
      if (text) {
        this._clipboardManager.copyText(text);
      }
      this._selectionManager.clearSelection();
      this.scheduleRender();
    } else {
      this._clipboardManager.readText().then((text) => {
        if (text) {
          this._onKey.fire({ key: text, domEvent: ev as unknown as KeyboardEvent });
        }
      });
    }
  };

  // --- Wheel handler for scrollback ---

  private handleWheel = (ev: WheelEvent): void => {
    ev.preventDefault();

    let lines = 0;
    switch (ev.deltaMode) {
      case WheelEvent.DOM_DELTA_PIXEL:
        // Trackpad: accumulate pixels, convert to lines
        this._pixelScrollAccumulator += ev.deltaY;
        const charHeight = this._renderer ? this._renderer.charHeight : 16;
        lines = Math.trunc(this._pixelScrollAccumulator / charHeight);
        this._pixelScrollAccumulator -= lines * charHeight;
        break;
      case WheelEvent.DOM_DELTA_LINE:
        lines = Math.round(ev.deltaY);
        break;
      case WheelEvent.DOM_DELTA_PAGE:
        lines = Math.round(ev.deltaY) * this._rows;
        break;
    }

    if (lines === 0) return;

    const maxOffset = this._emulator.buffer.scrollbackLineCount;
    const newOffset = Math.max(0, Math.min(maxOffset, this._scrollOffset - lines));
    if (newOffset !== this._scrollOffset) {
      this._scrollOffset = newOffset;
      this.scheduleRender();
    }
  };

  /** Map a keyboard event to an escape sequence string */
  private mapKeyToSequence(ev: KeyboardEvent): string | null {
    const modifiers = domModifiersToFlags(ev);
    const vk = domKeyToVK(ev.key);
    const isTDV = isTDVType(this._emulatorType);

    // TDV mode: delegate to TDV keyboard mapper
    if (isTDV && vk !== 0) {
      let modes = this._emulatorType === 'tdv2215'
        ? TerminalModes.TDV2215Mode
        : TerminalModes.TDV2200Mode;
      if (this._emulator instanceof TDV2200Emulator && this._emulator.is2115CompatibilityMode) {
        modes = TerminalModes.TDV2115Mode;
      }
      const seq = this._tdvKeyboardMapper.mapKey(vk, modifiers, modes);
      if (seq !== null) return seq;
      if (modifiers & KeyModifiers.Alt) return null; // a PUSH key without a string
      // A PC key that is a 4580 key (src/shared/spec/tdv2200/pc-keymap.json) and sends nothing
      // there sends nothing here either: PC F1 is P1, which sends nothing when it holds no string
      // (src/shared/spec/tdv2200/keys.json, G1, states A and B). Only keys with no 4580 key go on
      // to VT100.
      if (TDV2200KeyRegistry.getGridForVK(vk) !== null) return null;
    }

    // Ctrl+key combinations
    const control = mapUniversalControl(domControlVK(ev), modifiers);
    if (control !== null) return control;
    if (ev.ctrlKey && !ev.altKey && !ev.metaKey) {
      if (ev.key.length === 1) {
        const code = ev.key.toUpperCase().charCodeAt(0);
        if (code >= 0x40 && code <= 0x5F) {
          return String.fromCharCode(code - 0x40);
        }
      }
    }

    // Special keys
    let modes: number = TerminalModes.None;
    if (this._emulator.applicationCursorKeys) modes |= TerminalModes.ApplicationCursorKeys;
    if (this._emulator.applicationKeypad && !isTDV) modes |= TerminalModes.ApplicationKeypad;
    const padVK = (modes & TerminalModes.ApplicationKeypad) ? domKeypadToVK(ev.code) : 0;
    const special = this._vt100KeyboardMapper.mapKey(padVK || vk, modifiers, modes as TerminalModes);
    if (special !== null) return special;

    // Regular character
    if (ev.key.length === 1 && !ev.ctrlKey && !ev.altKey && !ev.metaKey) {
      return isTDV ? this._tdvKeyboardMapper.remapCharacter(ev.key) : ev.key;
    }

    return null;
  }
}

/** The key code of a key that gives a control code with CTRL; 0 for other keys */
function domControlVK(ev: KeyboardEvent): number {
  if (ev.key === ' ') return 32;
  if (ev.key === 'Backspace') return 8;
  if (ev.key === '6' || ev.code === 'Digit6') return 54;
  return /^[a-z]$/i.test(ev.key) ? ev.key.toUpperCase().charCodeAt(0) : 0;
}

/** The key code of a numeric pad key, from KeyboardEvent.code; 0 for other keys */
function domKeypadToVK(code: string): number {
  if (/^Numpad[0-9]$/.test(code)) return 96 + (code.charCodeAt(6) - 0x30);
  switch (code) {
    case 'NumpadMultiply': return 106;
    case 'NumpadAdd': return 107;
    case 'NumpadComma': return 108;
    case 'NumpadSubtract': return 109;
    case 'NumpadDecimal': return 110;
    case 'NumpadDivide': return 111;
    case 'NumpadEnter': return VK_PAD_ENTER;
    default: return 0;
  }
}

/** FitAddon-compatible class (built-in) */
export class FitAddon {
  private _terminal: Terminal | null = null;

  activate(terminal: Terminal): void {
    this._terminal = terminal;
  }

  /** Calculate optimal dimensions for the terminal container */
  proposeDimensions(): { cols: number; rows: number } | undefined {
    if (!this._terminal || !this._terminal.element) return undefined;
    const container = this._terminal.element;
    const rect = container.getBoundingClientRect();
    if (rect.width === 0 || rect.height === 0) return undefined;

    // Use actual font metrics from renderer when available
    const renderer = this._terminal.getRenderer();
    const charWidth = renderer ? renderer.charWidth : 8;
    const charHeight = renderer ? renderer.charHeight : 16;
    const cols = Math.max(1, Math.floor(rect.width / charWidth));
    const rows = Math.max(1, Math.floor(rect.height / charHeight));
    return { cols, rows };
  }

  /** Resize the terminal to fit its container.
   *  When bitmap fonts are active the grid stays fixed (e.g. 80×24) —
   *  only the CSS display size changes to fill the container. */
  fit(): void {
    if (!this._terminal) return;
    const renderer = this._terminal.getRenderer();
    if (renderer && renderer.isBitmapFontActive) {
      // Bitmap mode: don't change cols/rows, just re-fit CSS scaling
      return;
    }
    const dims = this.proposeDimensions();
    if (dims) {
      this._terminal.resize(dims.cols, dims.rows);
    }
  }

  dispose(): void {
    this._terminal = null;
  }
}
