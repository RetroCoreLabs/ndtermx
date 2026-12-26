/**
 * Virtual TDV2200 keyboard — shared DOM component.
 *
 * Renders the ND-246 keyboard layout with clickable keys.
 * A single instance can target any connected Terminal via dropdown.
 * Supports full layout (all ~90 keys) and compact layout (special keys only).
 */

import type { Terminal } from '../terminal/Terminal';
import { TDV2200KeyRegistry, TDVKeyColor, TDVKeyFlags } from './TDV2200KeyRegistry';
import type { TDVKeyDefinition, LanguageCode } from './TDV2200KeyRegistry';
import { remapNationalCharacter } from './TDVKeyboardMapper';

export type VirtualKeyboardLayout = 'full' | 'compact';

interface AttachedTerminal {
  terminal: Terminal;
  label: string;
}

/** Key rendering metadata for layout positioning */
interface KeyLayout {
  gridPos: string;
  x: number;
  y: number;
  width: number;
  height: number;
}

// Layout constants (matching C# TDV2200KeyVisualRegistry)
const STD_SIZE = 60;
const SPACING = 5;
const MAIN_X = 20;
const NAV_X = 1074;
const FUNC_X = 1314;

// Row Y positions (A=bottom to G=top)
const ROW_Y: Record<string, number> = {
  'A': 390, 'B': 325, 'C': 260, 'D': 195, 'E': 130, 'F': 65, 'G': 0,
};

// Special key dimensions, TDV2200KeyVisualRegistry.cs of the C# emulator
const MAIN_RIGHT = 1018;    // Right edge of the main area
const CAPS_WIDTH = 88;
const LOCK_WIDTH = 76;
const SHIFT_WIDTH = 106;
const SPACE_WIDTH = 515;
const RETURN_HEIGHT = 123;  // Double height
const KPENTER_HEIGHT = 125; // Double height
const KP0_WIDTH = 125;      // Double width

function navX(col: number): number { return NAV_X + col * (STD_SIZE + SPACING); }
function funcX(col: number): number { return FUNC_X + col * (STD_SIZE + SPACING); }
function mainX(col: number): number { return MAIN_X + col * (STD_SIZE + SPACING); }

/** Build the layout positions for all keys */
function buildKeyLayouts(): KeyLayout[] {
  const layouts: KeyLayout[] = [];
  const add = (gridPos: string, x: number, y: number, w: number = STD_SIZE, h: number = STD_SIZE) => {
    layouts.push({ gridPos, x, y, width: w, height: h });
  };

  // G-row (top)
  add('G0', mainX(0), ROW_Y['G']);
  for (let i = 1; i <= 8; i++) add(`G${i}`, mainX(i), ROW_Y['G']);
  add('G9', mainX(9), ROW_Y['G']);
  add('G10', mainX(10), ROW_Y['G']);
  add('G11', mainX(11), ROW_Y['G']);
  add('G12', mainX(12), ROW_Y['G']);
  add('G13', mainX(13), ROW_Y['G']);
  add('G14', mainX(14), ROW_Y['G'], MAIN_RIGHT - mainX(14));
  add('G47', navX(0), ROW_Y['G']);
  add('G48', navX(1), ROW_Y['G']);
  add('G49', navX(2), ROW_Y['G']);
  add('G51', funcX(0), ROW_Y['G']);
  add('G52', funcX(1), ROW_Y['G']);
  add('G53', funcX(2), ROW_Y['G']);
  add('G54', funcX(3), ROW_Y['G']);

  // F-row
  add('F47', navX(0), ROW_Y['F']);
  add('F48', navX(1), ROW_Y['F']);
  add('F49', navX(2), ROW_Y['F']);
  add('F51', funcX(0), ROW_Y['F']);
  add('F52', funcX(1), ROW_Y['F']);
  add('F53', funcX(2), ROW_Y['F']);
  add('F54', funcX(3), ROW_Y['F']);

  // E-row (number row)
  add('E0', mainX(0), ROW_Y['E'], CAPS_WIDTH);
  for (let i = 1; i <= 12; i++) add(`E${i}`, MAIN_X + CAPS_WIDTH + SPACING + (i - 1) * (STD_SIZE + SPACING), ROW_Y['E']);
  add('E13', MAIN_X + CAPS_WIDTH + SPACING + 12 * (STD_SIZE + SPACING), ROW_Y['E']);
  add('E14', MAIN_RIGHT - STD_SIZE, ROW_Y['E']);
  add('E47', navX(0), ROW_Y['E']);
  add('E48', navX(1), ROW_Y['E']);
  add('E49', navX(2), ROW_Y['E']);
  add('E51', funcX(0), ROW_Y['E']);
  add('E52', funcX(1), ROW_Y['E']);
  add('E53', funcX(2), ROW_Y['E']);
  add('E54', funcX(3), ROW_Y['E']);

  // D-row (QWERTY)
  add('D99', mainX(0), ROW_Y['D']);
  add('D0', mainX(1), ROW_Y['D']);
  for (let i = 1; i <= 12; i++) add(`D${i}`, mainX(i + 1), ROW_Y['D']);
  add('D13', mainX(14), ROW_Y['D'], MAIN_RIGHT - mainX(14));
  add('D47', navX(0), ROW_Y['D']);
  add('D48', navX(1), ROW_Y['D']);
  add('D49', navX(2), ROW_Y['D']);
  add('D51', funcX(0), ROW_Y['D']);
  add('D52', funcX(1), ROW_Y['D']);
  add('D53', funcX(2), ROW_Y['D']);
  add('D54', funcX(3), ROW_Y['D']);

  // C-row (ASDF)
  add('C99', mainX(0), ROW_Y['C']);
  add('C0', mainX(1), ROW_Y['C'], LOCK_WIDTH);
  const c1 = mainX(1) + LOCK_WIDTH + SPACING;
  for (let i = 1; i <= 11; i++) add(`C${i}`, c1 + (i - 1) * (STD_SIZE + SPACING), ROW_Y['C']);
  add('C12', c1 + 11 * (STD_SIZE + SPACING), ROW_Y['C'], 72);
  add('C13', MAIN_RIGHT - STD_SIZE, ROW_Y['C'], STD_SIZE, RETURN_HEIGHT);
  add('C47', navX(0), ROW_Y['C']);
  add('C48', navX(1), ROW_Y['C']);
  add('C49', navX(2), ROW_Y['C']);
  add('C51', funcX(0), ROW_Y['C']);
  add('C52', funcX(1), ROW_Y['C']);
  add('C53', funcX(2), ROW_Y['C']);
  add('C54', funcX(3), ROW_Y['C']);

  // B-row (ZXCV)
  add('B99', mainX(0), ROW_Y['B'], SHIFT_WIDTH);
  for (let i = 0; i <= 10; i++) add(`B${i}`, MAIN_X + SHIFT_WIDTH + SPACING + i * (STD_SIZE + SPACING), ROW_Y['B']);
  add('B11', MAIN_X + SHIFT_WIDTH + SPACING + 11 * (STD_SIZE + SPACING), ROW_Y['B'], SHIFT_WIDTH);
  add('B47', navX(0), ROW_Y['B']);
  add('B48', navX(1), ROW_Y['B']);
  add('B49', navX(2), ROW_Y['B']);
  add('B51', funcX(0), ROW_Y['B']);
  add('B52', funcX(1), ROW_Y['B']);
  add('B53', funcX(2), ROW_Y['B']);
  add('B54', funcX(3), ROW_Y['B'], STD_SIZE, KPENTER_HEIGHT);

  // A-row (bottom)
  add('A5', 261, ROW_Y['A'], SPACE_WIDTH);
  add('A47', navX(0), ROW_Y['A']);
  add('A48', navX(1), ROW_Y['A']);
  add('A49', navX(2), ROW_Y['A']);
  add('A51', funcX(0), ROW_Y['A'], KP0_WIDTH);
  add('A53', funcX(2), ROW_Y['A']);

  return layouts;
}

const ALL_LAYOUTS = buildKeyLayouts();

// Compact mode: only show special/function keys (orange/brown), not alphanumeric
const COMPACT_GRID_POSITIONS = new Set([
  // G-row: all special keys
  'G0', 'G1', 'G2', 'G3', 'G4', 'G5', 'G6', 'G7', 'G8',
  'G9', 'G10', 'G11', 'G12', 'G13', 'G14',
  'G47', 'G48', 'G49', 'G51', 'G52', 'G53', 'G54',
  // F-row: function keys
  'F47', 'F48', 'F49', 'F51', 'F52', 'F53', 'F54',
  // Nav and function keys from other rows
  'E47', 'E48', 'E49', 'E51', 'E52', 'E53', 'E54',
  'D47', 'D48', 'D49', 'D99',
  'C47', 'C48', 'C49', 'C99',
  'B47', 'B48', 'B49',
  'A47', 'A48', 'A49',
  // Important keys
  'E13', 'E14', 'D13', 'C13',
]);

/** Keys with lines of text that are the same in all languages */
const TEXT_LINES: Record<string, string[]> = {
  'E47': ['>>', '<<'], 'E49': ['><', '<>'], 'F47': ['-', 'TAB', '+'],
  'F48': ['...)', '(...'], 'F49': ['aaa', 'aaa'], 'E14': ['a'], 'B54': ['E', 'N', 'T', 'E', 'R'],
};

/** Small texts in the top left corner of keys */
const CORNER_TEXTS: Record<string, string> = {
  'F52': 'SI', 'F53': 'SO', 'F54': 'CLEAR', 'E51': '000', 'E52': '00', 'E53': '0', 'E54': '+',
};

/** Arrow glyph definition for navigation keys */
interface NavArrowGlyph {
  dir: 'up' | 'down' | 'left' | 'right';
  style: 'single' | 'double' | 'tab';
}

/** Navigation keys that should render SVG arrow glyphs instead of Unicode text */
const NAV_ARROW_GLYPHS: Record<string, NavArrowGlyph> = {
  'C48': { dir: 'up', style: 'single' },     // UP arrow
  'A48': { dir: 'down', style: 'single' },    // DOWN arrow
  'B47': { dir: 'left', style: 'single' },    // LEFT arrow
  'B49': { dir: 'right', style: 'single' },   // RIGHT arrow
  'C47': { dir: 'left', style: 'double' },    // FIELDLEFT (double arrow)
  'C49': { dir: 'right', style: 'double' },   // FIELDRIGHT (double arrow)
  'A47': { dir: 'left', style: 'tab' },       // TABLEFT (arrow with bar)
  'A49': { dir: 'right', style: 'tab' },      // TABRIGHT (arrow with bar)
};

export class VirtualKeyboard {
  private static _nextId = 0;
  private _instanceId: number;
  private _container: HTMLElement;
  private _svgRoot: SVGSVGElement | null = null;
  private _terminals: AttachedTerminal[] = [];
  private _activeTerminal: Terminal | null = null;
  private _layout: VirtualKeyboardLayout = 'full';
  private _language: LanguageCode = 'no';
  private _visible: boolean = false;
  private _keyElements: Map<string, SVGGElement> = new Map();
  private _toggleLeds: Map<string, SVGCircleElement> = new Map();

  // LED state
  private _ledClear: boolean = false;
  private _ledSet: boolean = false;
  private _ledBlink: boolean = false;

  // Modifier state for virtual clicks
  private _shiftActive: boolean = false;
  private _ctrlActive: boolean = false;

  // Toggle key state (CAPS, LOCK)
  private _toggleStates: Map<string, boolean> = new Map();

  constructor(container: HTMLElement) {
    this._instanceId = VirtualKeyboard._nextId++;
    this._container = container;
    this.render();
  }

  // --- Terminal management ---

  attachTerminal(terminal: Terminal, label: string): void {
    this._terminals.push({ terminal, label });
    if (this._terminals.length === 1) {
      this._activeTerminal = terminal;
    }
    this.updateSelector();
  }

  detachTerminal(terminal: Terminal): void {
    const idx = this._terminals.findIndex(t => t.terminal === terminal);
    if (idx >= 0) {
      this._terminals.splice(idx, 1);
      if (this._activeTerminal === terminal) {
        this._activeTerminal = this._terminals.length > 0 ? this._terminals[0].terminal : null;
      }
      this.updateSelector();
    }
  }

  selectTerminal(terminal: Terminal): void {
    this._activeTerminal = terminal;
    this.updateSelector();
  }

  // --- Layout and visibility ---

  setLayout(mode: VirtualKeyboardLayout): void {
    if (this._layout === mode) return;
    this._layout = mode;
    this.render();
  }

  setLanguage(lang: LanguageCode): void {
    if (this._language === lang) return;
    const previous = this._language;
    this._language = lang;
    this.updateLabels(previous);
  }

  show(): void { this._visible = true; this._container.style.display = 'block'; }
  hide(): void { this._visible = false; this._container.style.display = 'none'; }
  toggle(): void { this._visible ? this.hide() : this.show(); }

  get visible(): boolean { return this._visible; }
  get layout(): VirtualKeyboardLayout { return this._layout; }
  get language(): LanguageCode { return this._language; }

  // --- LED state ---
  updateLEDs(clear: boolean, set: boolean, blink: boolean): void {
    this._ledClear = clear;
    this._ledSet = set;
    this._ledBlink = blink;
    this.renderLEDIndicators();
  }

  /** Render LED indicator circles on the keyboard SVG */
  private renderLEDIndicators(): void {
    if (!this._svgRoot) return;

    // Remove existing LED indicators
    const existing = this._svgRoot.querySelectorAll('.retroterm-led');
    for (let i = 0; i < existing.length; i++) existing[i].remove();

    // The message lamp is the only one this class is told about
    const message = !this._ledClear && (this._ledSet || this._ledBlink);
    const labels = ['L1 EXP', 'L2 APP', 'L3 BSY', 'L4 MSG'];
    const ledDefs = labels.map((label, i) => ({
      label, on: i === 3 && message, blink: i === 3 && this._ledBlink, x: 85 + 130 * i, y: 95,
    }));

    for (const led of ledDefs) {
      const g = document.createElementNS('http://www.w3.org/2000/svg', 'g');
      g.classList.add('retroterm-led');

      // LED circle
      const circle = document.createElementNS('http://www.w3.org/2000/svg', 'circle');
      circle.setAttribute('cx', String(led.x));
      circle.setAttribute('cy', String(led.y));
      circle.setAttribute('r', '6');
      circle.setAttribute('fill', led.on ? '#00ff00' : '#333333');
      circle.setAttribute('stroke', '#666');
      circle.setAttribute('stroke-width', '1');

      // Blink animation
      if (led.on && led.blink) {
        const animate = document.createElementNS('http://www.w3.org/2000/svg', 'animate');
        animate.setAttribute('attributeName', 'fill');
        animate.setAttribute('values', '#00ff00;#333333;#00ff00');
        animate.setAttribute('dur', '1s');
        animate.setAttribute('repeatCount', 'indefinite');
        circle.appendChild(animate);
      }

      g.appendChild(circle);

      // LED label
      const text = document.createElementNS('http://www.w3.org/2000/svg', 'text');
      text.setAttribute('x', String(led.x));
      text.setAttribute('y', String(led.y + 18));
      text.setAttribute('text-anchor', 'middle');
      text.setAttribute('fill', '#999');
      text.setAttribute('font-size', '8');
      text.setAttribute('font-family', 'sans-serif');
      text.textContent = led.label;
      g.appendChild(text);

      this._svgRoot.appendChild(g);
    }
  }

  // --- Rendering ---

  private render(): void {
    this._container.innerHTML = '';
    this._keyElements.clear();
    this._toggleLeds.clear();

    const layouts = this._layout === 'compact'
      ? ALL_LAYOUTS.filter(l => COMPACT_GRID_POSITIONS.has(l.gridPos))
      : ALL_LAYOUTS;

    // Compute bounding box for viewBox
    let maxX = 0, maxY = 0;
    for (let i = 0; i < layouts.length; i++) {
      const l = layouts[i];
      const r = l.x + l.width;
      const b = l.y + l.height;
      if (r > maxX) maxX = r;
      if (b > maxY) maxY = b;
    }

    const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    svg.setAttribute('viewBox', `0 0 ${maxX + 10} ${maxY + 10}`);
    svg.style.width = '100%';
    svg.style.height = '100%';
    svg.style.userSelect = 'none';
    svg.classList.add('retroterm-vk');
    this._svgRoot = svg;

    // Gradient definitions for 3D concave key effect
    const defs = document.createElementNS('http://www.w3.org/2000/svg', 'defs');
    const gradients: [string, string, string][] = [
      [`key-grad-white-${this._instanceId}`, '#e8e8e8', '#b0b0b0'],
      [`key-grad-orange-${this._instanceId}`, '#d88830', '#a06020'],
      [`key-grad-brown-${this._instanceId}`, '#9b7918', '#6b5010'],
    ];
    for (const [id, inner, outer] of gradients) {
      const grad = document.createElementNS('http://www.w3.org/2000/svg', 'radialGradient');
      grad.setAttribute('id', id);
      grad.setAttribute('cx', '50%');
      grad.setAttribute('cy', '40%');
      grad.setAttribute('r', '60%');
      const stop1 = document.createElementNS('http://www.w3.org/2000/svg', 'stop');
      stop1.setAttribute('offset', '0%');
      stop1.setAttribute('stop-color', inner);
      const stop2 = document.createElementNS('http://www.w3.org/2000/svg', 'stop');
      stop2.setAttribute('offset', '100%');
      stop2.setAttribute('stop-color', outer);
      grad.appendChild(stop1);
      grad.appendChild(stop2);
      defs.appendChild(grad);
    }
    svg.appendChild(defs);

    // Background
    const bg = document.createElementNS('http://www.w3.org/2000/svg', 'rect');
    bg.setAttribute('width', String(maxX + 10));
    bg.setAttribute('height', String(maxY + 10));
    bg.setAttribute('fill', '#2a2a2a');
    bg.setAttribute('rx', '8');
    svg.appendChild(bg);

    // Render keys
    for (let i = 0; i < layouts.length; i++) {
      const layout = layouts[i];
      const keyDef = TDV2200KeyRegistry.getKey(layout.gridPos);
      if (!keyDef) continue;

      const g = this.createKeyElement(layout, keyDef);
      svg.appendChild(g);
      this._keyElements.set(layout.gridPos, g);
    }

    this._container.appendChild(svg);
    this.renderLEDIndicators();

    // Terminal selector (if multiple terminals)
    this.updateSelector();
  }

  private createKeyElement(layout: KeyLayout, keyDef: TDVKeyDefinition): SVGGElement {
    const g = document.createElementNS('http://www.w3.org/2000/svg', 'g');
    g.setAttribute('data-grid', layout.gridPos);
    g.style.cursor = 'pointer';

    const cx = layout.x + layout.width / 2;
    const cy = layout.y + layout.height / 2;

    // Key background with gradient fill for 3D concave look
    const rect = document.createElementNS('http://www.w3.org/2000/svg', 'rect');
    rect.setAttribute('x', String(layout.x));
    rect.setAttribute('y', String(layout.y));
    rect.setAttribute('width', String(layout.width));
    rect.setAttribute('height', String(layout.height));
    rect.setAttribute('rx', '4');
    rect.setAttribute('fill', this.getKeyGradient(keyDef.color));
    rect.setAttribute('stroke', '#555');
    rect.setAttribute('stroke-width', '1');
    g.appendChild(rect);

    // Inner concave circle for standard-size keys
    const minDim = Math.min(layout.width, layout.height);
    if (minDim >= 50) {
      const inner = document.createElementNS('http://www.w3.org/2000/svg', 'ellipse');
      inner.setAttribute('cx', String(cx));
      inner.setAttribute('cy', String(cy));
      inner.setAttribute('rx', String(Math.min(layout.width * 0.38, 24)));
      inner.setAttribute('ry', String(Math.min(layout.height * 0.38, 24)));
      inner.setAttribute('fill', 'rgba(0,0,0,0.08)');
      inner.setAttribute('pointer-events', 'none');
      g.appendChild(inner);
    }

    // SVG glyph for special keys, or text labels
    const textColor = this.getTextColor(keyDef.color);

    // Check if this nav key needs an SVG arrow glyph
    const arrowGlyph = NAV_ARROW_GLYPHS[layout.gridPos];

    if (layout.gridPos === 'C13') {
      // RETURN key: curved return-arrow glyph
      this.addReturnGlyph(g, cx, cy, textColor);
    } else if (layout.gridPos === 'E13') {
      // NEWPARA/backspace key: leftward arrow with bar
      this.addBackspaceGlyph(g, cx, cy, textColor);
    } else if (arrowGlyph) {
      // Navigation arrow SVG glyph
      this.addNavArrowGlyph(g, cx, cy, textColor, arrowGlyph);
    } else {
      this.addTexts(g, layout, keyDef);
    }

    // LED indicator for toggle keys (CAPS, LOCK)
    if (keyDef.flags & TDVKeyFlags.IsToggle) {
      const led = document.createElementNS('http://www.w3.org/2000/svg', 'circle');
      led.setAttribute('cx', String(layout.x + 14));
      led.setAttribute('cy', String(cy));
      led.setAttribute('r', '4');
      led.setAttribute('fill', this._toggleStates.get(layout.gridPos) ? '#00ff00' : '#333');
      led.setAttribute('stroke', '#666');
      led.setAttribute('stroke-width', '0.5');
      g.appendChild(led);
      this._toggleLeds.set(layout.gridPos, led);
    }

    // Click handler
    g.addEventListener('mousedown', (ev) => {
      ev.preventDefault();
      this.handleKeyClick(layout.gridPos, keyDef, ev as MouseEvent);
      rect.setAttribute('fill', this.getPressedColor(keyDef.color));
    });
    g.addEventListener('mouseup', () => {
      // Keep modifier keys visually pressed when active (sticky toggle)
      if ((keyDef.flags & TDVKeyFlags.IsModifier) && this.isModifierActive(keyDef.name)) {
        return;
      }
      rect.setAttribute('fill', this.getKeyGradient(keyDef.color));
    });
    g.addEventListener('mouseleave', () => {
      if ((keyDef.flags & TDVKeyFlags.IsModifier) && this.isModifierActive(keyDef.name)) {
        return;
      }
      rect.setAttribute('fill', this.getKeyGradient(keyDef.color));
    });

    return g;
  }

  /** Add the texts of a key in the current language */
  private addTexts(g: SVGGElement, layout: KeyLayout, keyDef: TDVKeyDefinition): void {
    const cx = layout.x + layout.width / 2;
    const cy = layout.y + layout.height / 2;
    const color = this.getTextColor(keyDef.color);
    const add = (content: string, x: number, y: number, size: number): SVGTextElement => {
      const text = document.createElementNS('http://www.w3.org/2000/svg', 'text');
      text.setAttribute('x', String(x));
      text.setAttribute('y', String(y));
      text.setAttribute('text-anchor', 'middle');
      text.setAttribute('fill', color);
      text.setAttribute('font-size', String(size));
      text.setAttribute('font-family', 'sans-serif');
      text.setAttribute('font-weight', 'bold');
      text.setAttribute('pointer-events', 'none');
      text.textContent = content;
      g.appendChild(text);
      return text;
    };

    const lines = TEXT_LINES[layout.gridPos];
    if (lines) {
      const size = layout.gridPos === 'E14' ? 20 : 12;
      const step = size + 2;
      for (let i = 0; i < lines.length; i++) {
        const text = add(lines[i], cx, cy + size / 3 + (i - (lines.length - 1) / 2) * step, size);
        if (layout.gridPos === 'F49' && i === 1) text.setAttribute('text-decoration', 'underline');
      }
      if (layout.gridPos === 'E14') { // the "a" is struck out
        const slash = document.createElementNS('http://www.w3.org/2000/svg', 'line');
        slash.setAttribute('x1', String(cx - 7));
        slash.setAttribute('y1', String(cy + 9));
        slash.setAttribute('x2', String(cx + 7));
        slash.setAttribute('y2', String(cy - 7));
        slash.setAttribute('stroke', color);
        slash.setAttribute('stroke-width', '1.7');
        slash.setAttribute('pointer-events', 'none');
        g.appendChild(slash);
      }
      return;
    }

    const label = TDV2200KeyRegistry.getLabel(layout.gridPos, this._language);
    if (!label || !label.primary) return;
    if (label.shifted && label.shifted.toLowerCase() !== label.primary.toLowerCase()) {
      // Stacked labels: shifted above center, primary below center
      add(label.shifted, cx, cy - 6, 11);
      add(label.primary, cx, cy + 14, 11);
    } else {
      // Single centered label (includes letter keys showing just uppercase)
      const x = (keyDef.flags & TDVKeyFlags.IsToggle) ? cx + 8 : cx;
      add(label.primary, x, cy + 4, label.primary.length > 4 ? 9 : 11);
    }

    const corner = CORNER_TEXTS[layout.gridPos];
    if (corner) {
      add(corner, layout.x + 2, layout.y + 9, 7).setAttribute('text-anchor', 'start');
    }
  }

  /** Draw a curved return-arrow glyph (like a real keyboard) */
  private addReturnGlyph(g: SVGGElement, cx: number, cy: number, color: string): void {
    const path = document.createElementNS('http://www.w3.org/2000/svg', 'path');
    // Curved arrow: down from top-right, left, with arrowhead
    const d = `M ${cx + 10} ${cy - 12} L ${cx + 10} ${cy + 2} Q ${cx + 10} ${cy + 6} ${cx + 6} ${cy + 6} L ${cx - 8} ${cy + 6} M ${cx - 8} ${cy + 6} L ${cx - 3} ${cy + 1} M ${cx - 8} ${cy + 6} L ${cx - 3} ${cy + 11}`;
    path.setAttribute('d', d);
    path.setAttribute('stroke', color);
    path.setAttribute('stroke-width', '2');
    path.setAttribute('fill', 'none');
    path.setAttribute('stroke-linecap', 'round');
    path.setAttribute('stroke-linejoin', 'round');
    path.setAttribute('pointer-events', 'none');
    g.appendChild(path);
  }

  /** Draw a backspace/newpara arrow glyph (leftward arrow with bar) */
  private addBackspaceGlyph(g: SVGGElement, cx: number, cy: number, color: string): void {
    const path = document.createElementNS('http://www.w3.org/2000/svg', 'path');
    // Leftward arrow with vertical bar at start
    const d = `M ${cx + 12} ${cy} L ${cx - 6} ${cy} M ${cx - 6} ${cy} L ${cx - 1} ${cy - 6} M ${cx - 6} ${cy} L ${cx - 1} ${cy + 6} M ${cx - 10} ${cy - 8} L ${cx - 10} ${cy + 8}`;
    path.setAttribute('d', d);
    path.setAttribute('stroke', color);
    path.setAttribute('stroke-width', '2');
    path.setAttribute('fill', 'none');
    path.setAttribute('stroke-linecap', 'round');
    path.setAttribute('stroke-linejoin', 'round');
    path.setAttribute('pointer-events', 'none');
    g.appendChild(path);
  }

  /** Draw navigation arrow glyphs (single, double, or tab arrows) */
  private addNavArrowGlyph(g: SVGGElement, cx: number, cy: number, color: string, glyph: NavArrowGlyph): void {
    const path = document.createElementNS('http://www.w3.org/2000/svg', 'path');
    const s = 10; // arrow half-size
    const hs = 6; // arrowhead size
    let d = '';

    if (glyph.style === 'single') {
      // Simple single arrow
      switch (glyph.dir) {
        case 'up':
          d = `M ${cx} ${cy - s} L ${cx} ${cy + s} M ${cx} ${cy - s} L ${cx - hs} ${cy - s + hs} M ${cx} ${cy - s} L ${cx + hs} ${cy - s + hs}`;
          break;
        case 'down':
          d = `M ${cx} ${cy + s} L ${cx} ${cy - s} M ${cx} ${cy + s} L ${cx - hs} ${cy + s - hs} M ${cx} ${cy + s} L ${cx + hs} ${cy + s - hs}`;
          break;
        case 'left':
          d = `M ${cx - s} ${cy} L ${cx + s} ${cy} M ${cx - s} ${cy} L ${cx - s + hs} ${cy - hs} M ${cx - s} ${cy} L ${cx - s + hs} ${cy + hs}`;
          break;
        case 'right':
          d = `M ${cx + s} ${cy} L ${cx - s} ${cy} M ${cx + s} ${cy} L ${cx + s - hs} ${cy - hs} M ${cx + s} ${cy} L ${cx + s - hs} ${cy + hs}`;
          break;
      }
    } else if (glyph.style === 'double') {
      // Double-headed arrow (field navigation)
      const g2 = 3; // gap between the two arrowheads
      switch (glyph.dir) {
        case 'left':
          d = `M ${cx - s} ${cy} L ${cx + s} ${cy} M ${cx - s} ${cy} L ${cx - s + hs} ${cy - hs} M ${cx - s} ${cy} L ${cx - s + hs} ${cy + hs} M ${cx - s + g2} ${cy} L ${cx - s + g2 + hs} ${cy - hs} M ${cx - s + g2} ${cy} L ${cx - s + g2 + hs} ${cy + hs}`;
          break;
        case 'right':
          d = `M ${cx + s} ${cy} L ${cx - s} ${cy} M ${cx + s} ${cy} L ${cx + s - hs} ${cy - hs} M ${cx + s} ${cy} L ${cx + s - hs} ${cy + hs} M ${cx + s - g2} ${cy} L ${cx + s - g2 - hs} ${cy - hs} M ${cx + s - g2} ${cy} L ${cx + s - g2 - hs} ${cy + hs}`;
          break;
      }
    } else if (glyph.style === 'tab') {
      // Tab arrow (arrow with vertical bar at the end)
      switch (glyph.dir) {
        case 'left':
          d = `M ${cx + s} ${cy} L ${cx - s + 4} ${cy} M ${cx - s + 4} ${cy} L ${cx - s + 4 + hs} ${cy - hs} M ${cx - s + 4} ${cy} L ${cx - s + 4 + hs} ${cy + hs} M ${cx - s} ${cy - 8} L ${cx - s} ${cy + 8}`;
          break;
        case 'right':
          d = `M ${cx - s} ${cy} L ${cx + s - 4} ${cy} M ${cx + s - 4} ${cy} L ${cx + s - 4 - hs} ${cy - hs} M ${cx + s - 4} ${cy} L ${cx + s - 4 - hs} ${cy + hs} M ${cx + s} ${cy - 8} L ${cx + s} ${cy + 8}`;
          break;
      }
    }

    path.setAttribute('d', d);
    path.setAttribute('stroke', color);
    path.setAttribute('stroke-width', '2');
    path.setAttribute('fill', 'none');
    path.setAttribute('stroke-linecap', 'round');
    path.setAttribute('stroke-linejoin', 'round');
    path.setAttribute('pointer-events', 'none');
    g.appendChild(path);
  }

  /** Check if a modifier key is currently active */
  private isModifierActive(name: string): boolean {
    if (name === 'LSHIFT' || name === 'RSHIFT') return this._shiftActive;
    if (name === 'CTRL') return this._ctrlActive;
    return false;
  }

  /** Update visual state of all modifier keys to match internal state */
  private updateModifierVisuals(): void {
    this.updateModifierKeyVisual('B99', this._shiftActive);
    this.updateModifierKeyVisual('B11', this._shiftActive);
    this.updateModifierKeyVisual('D0', this._ctrlActive);
  }

  private updateModifierKeyVisual(gridPos: string, active: boolean): void {
    const g = this._keyElements.get(gridPos);
    if (!g) return;
    const rect = g.querySelector('rect');
    const keyDef = TDV2200KeyRegistry.getKey(gridPos);
    if (rect && keyDef) {
      rect.setAttribute('fill', active ? this.getPressedColor(keyDef.color) : this.getKeyGradient(keyDef.color));
    }
  }

  private handleKeyClick(gridPos: string, keyDef: TDVKeyDefinition, ev?: MouseEvent): void {
    if (!this._activeTerminal) return;

    // Handle modifier keys (VK click toggles)
    if (keyDef.flags & TDVKeyFlags.IsModifier) {
      if (keyDef.name === 'LSHIFT' || keyDef.name === 'RSHIFT') {
        this._shiftActive = !this._shiftActive;
      } else if (keyDef.name === 'CTRL') {
        this._ctrlActive = !this._ctrlActive;
      }
      this.updateModifierVisuals();
      return;
    }

    // Handle toggle keys (CAPS, LOCK)
    if (keyDef.flags & TDVKeyFlags.IsToggle) {
      const current = this._toggleStates.get(gridPos) ?? false;
      this._toggleStates.set(gridPos, !current);
      this.updateToggleLED(gridPos, !current);
      return;
    }

    // Physical keyboard modifiers override VK sticky state
    if (ev) {
      if (ev.shiftKey) this._shiftActive = true;
      if (ev.ctrlKey) this._ctrlActive = true;
    }

    // CTRL and CLEAR: the terminal's own CLEAR, nothing to the host (rt_vkeyboard_press)
    if (TDV2200KeyRegistry.isLocalClear(gridPos, this._ctrlActive)) {
      this._shiftActive = false;
      this._ctrlActive = false;
      this.updateModifierVisuals();
      this._activeTerminal.pressClearKey();
      return;
    }

    // Determine effective shift state.
    // TDV labels store uppercase as primary for letter keys (CAPS-as-default),
    // so we must distinguish letter keys from other keys.
    const capsActive = this._toggleStates.get('E0') ?? false;
    const label = TDV2200KeyRegistry.getLabel(gridPos, this._language);

    // Detect letter key: primary is a single uppercase letter, shifted is its lowercase
    const isLetterKey = label !== null
      && label.primary !== null && label.shifted !== null
      && label.primary.length === 1 && label.shifted.length === 1
      && label.primary.toUpperCase() === label.primary
      && label.shifted === label.primary.toLowerCase();

    let effectiveShift: boolean;
    if (isLetterKey) {
      effectiveShift = capsActive ? !this._shiftActive : this._shiftActive;
    } else {
      effectiveShift = this._shiftActive;
    }

    const isPad = !!(keyDef.flags & TDVKeyFlags.IsNumericPad);

    // Get sequence from registry
    const seq = TDV2200KeyRegistry.getSequence(
      gridPos, true, false,
      effectiveShift, this._ctrlActive,
    );

    // A key whose legend is not the character it types: D54 (legend a space sign) sends 20, and
    // nothing with CTRL (src/shared/spec/tdv2200/keys.json, measured on the 2200/9 S firmware). As
    // the text of the key in src/c/shared/terminal/keys_table.c.
    const typed = TDV2200KeyRegistry.getTypedText(gridPos);

    if (seq !== null) {
      this.sendSequence(seq);
    } else if (typed !== null) {
      if (!this._ctrlActive) this.sendSequence(typed);
    } else if (label) {
      // No escape sequence -- fall back to ASCII based on label and shift state
      let ch: string | null = null;
      if (isLetterKey) {
        ch = effectiveShift ? label.primary : label.shifted;
      } else if (effectiveShift && label.shifted && !isPad) {
        ch = label.shifted;
      } else if (label.primary && label.primary.length === 1) {
        ch = label.primary;
      }
      if (ch !== null && ch.length === 1) {
        if (!this._ctrlActive || isPad) {
          this.sendSequence(remapNationalCharacter(ch, this._language));
        } else if (gridPos === 'A5') {
          this.sendSequence('\x00');
        } else if (/[A-Za-z]/.test(ch)) {
          this.sendSequence(String.fromCharCode(ch.charCodeAt(0) & 0x1F));
        } else if (ch.toLowerCase() === ch.toUpperCase()) {
          this.sendSequence(remapNationalCharacter(ch, this._language));
        }
        // CTRL with a national letter has no code
      }
    }

    // Reset modifiers after key press (sticky behavior)
    this._shiftActive = false;
    this._ctrlActive = false;
    this.updateModifierVisuals();
  }

  /** Send a key sequence to the active terminal */
  private sendSequence(seq: string): void {
    if (!this._activeTerminal) return;
    const syntheticEvent = new KeyboardEvent('keydown', {
      key: seq,
      bubbles: false,
      cancelable: true,
    });
    (this._activeTerminal as any)._onKey?.fire({ key: seq, domEvent: syntheticEvent });
  }

  /** Set the toggle LED state for CAPS or LOCK keys */
  updateToggleLED(gridPos: string, active: boolean): void {
    const led = this._toggleLeds.get(gridPos);
    if (led) {
      led.setAttribute('fill', active ? '#00ff00' : '#333');
    }
  }

  private getKeyGradient(color: TDVKeyColor): string {
    switch (color) {
      case TDVKeyColor.Orange: return `url(#key-grad-orange-${this._instanceId})`;
      case TDVKeyColor.Brown: return `url(#key-grad-brown-${this._instanceId})`;
      case TDVKeyColor.White:
      default: return `url(#key-grad-white-${this._instanceId})`;
    }
  }

  private getKeyColor(color: TDVKeyColor): string {
    switch (color) {
      case TDVKeyColor.Orange: return '#c87828';
      case TDVKeyColor.Brown: return '#8b6914';
      case TDVKeyColor.White:
      default: return '#d4d4d4';
    }
  }

  private getPressedColor(color: TDVKeyColor): string {
    switch (color) {
      case TDVKeyColor.Orange: return '#a06020';
      case TDVKeyColor.Brown: return '#705510';
      case TDVKeyColor.White:
      default: return '#aaaaaa';
    }
  }

  private getTextColor(color: TDVKeyColor): string {
    switch (color) {
      case TDVKeyColor.Orange:
      case TDVKeyColor.Brown: return '#ffffff';
      case TDVKeyColor.White:
      default: return '#222222';
    }
  }

  /** Write the texts of the keys whose labels differ from those of the previous language */
  private updateLabels(previous: LanguageCode): void {
    for (const [gridPos, g] of this._keyElements) {
      const before = TDV2200KeyRegistry.getLabel(gridPos, previous);
      const label = TDV2200KeyRegistry.getLabel(gridPos, this._language);
      if (before?.primary === label?.primary && before?.shifted === label?.shifted) continue;

      const texts = g.querySelectorAll('text');
      const layout = ALL_LAYOUTS.find((l) => l.gridPos === gridPos);
      const keyDef = TDV2200KeyRegistry.getKey(gridPos);
      if (texts.length === 0 || !layout || !keyDef || TEXT_LINES[gridPos]) continue;
      for (let i = 0; i < texts.length; i++) texts[i].remove();
      this.addTexts(g, layout, keyDef);
    }
  }

  private updateSelector(): void {
    // Remove existing selector
    const existing = this._container.querySelector('.retroterm-vk-selector');
    if (existing) existing.remove();

    if (this._terminals.length <= 1) return;

    const select = document.createElement('select');
    select.className = 'retroterm-vk-selector';
    select.style.cssText = 'position:absolute;top:4px;right:4px;font-size:12px;';

    for (let i = 0; i < this._terminals.length; i++) {
      const opt = document.createElement('option');
      opt.value = String(i);
      opt.textContent = this._terminals[i].label;
      if (this._terminals[i].terminal === this._activeTerminal) {
        opt.selected = true;
      }
      select.appendChild(opt);
    }

    select.addEventListener('change', () => {
      const idx = parseInt(select.value, 10);
      if (idx >= 0 && idx < this._terminals.length) {
        this._activeTerminal = this._terminals[idx].terminal;
      }
    });

    this._container.style.position = 'relative';
    this._container.appendChild(select);
  }

  /** Visually press a key by VK code (for physical keyboard sync) */
  highlightKey(vkCode: number): void {
    const gridPos = TDV2200KeyRegistry.getGridForVK(vkCode);
    if (!gridPos) return;
    this.highlightGridKey(gridPos);
  }

  /** Visually release a key by VK code */
  unhighlightKey(vkCode: number): void {
    const gridPos = TDV2200KeyRegistry.getGridForVK(vkCode);
    if (!gridPos) return;
    this.unhighlightGridKey(gridPos);
  }

  /** Visually press a key by grid position directly */
  highlightGridKey(gridPos: string): void {
    const g = this._keyElements.get(gridPos);
    if (!g) return;
    const rect = g.querySelector('rect');
    const keyDef = TDV2200KeyRegistry.getKey(gridPos);
    if (rect && keyDef) rect.setAttribute('fill', this.getPressedColor(keyDef.color));
  }

  /** Visually release a key by grid position directly */
  unhighlightGridKey(gridPos: string): void {
    const g = this._keyElements.get(gridPos);
    if (!g) return;
    const rect = g.querySelector('rect');
    const keyDef = TDV2200KeyRegistry.getKey(gridPos);
    if (rect && keyDef) rect.setAttribute('fill', this.getKeyGradient(keyDef.color));
  }

  /** Clean up DOM elements */
  dispose(): void {
    this._container.innerHTML = '';
    this._keyElements.clear();
    this._terminals.length = 0;
    this._activeTerminal = null;
    this._svgRoot = null;
  }
}
