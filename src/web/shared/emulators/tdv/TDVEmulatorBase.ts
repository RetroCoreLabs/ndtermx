/**
 * Base class for TDV (Tandberg Data Video) terminal emulators.
 * Extends TerminalEmulatorBase with TDV-specific features via composition.
 * Port of C# TDVEmulatorBase.
 */

import { TerminalEmulatorBase } from '../TerminalEmulatorBase';
import { CursorStyle } from '../CursorState';
import { EscapeSequenceParser } from '../../parser/EscapeSequenceParser';
import { EventEmitter } from '../../terminal/Disposable';
import { TDVProtectedAreas } from './components/TDVProtectedAreas';
import { TDVWorkAreas } from './components/TDVWorkAreas';
import { TDVMessageLEDs, TDVMessageLEDType } from './components/TDVMessageLEDs';
import { TDVRectangleOperations } from './components/TDVRectangleOperations';
import { TDVPushKeys } from './components/TDVPushKeys';
import { TDVCharacterSetType } from './components/TDVCharacterSets';
import type { ICharacterSetEmulator } from './components/TDVCharacterSetManager';

export abstract class TDVEmulatorBase extends TerminalEmulatorBase implements ICharacterSetEmulator {
  // TDV modes
  smoothScrollMode: boolean = false;
  blinkMode: boolean = false;
  enhancedBlinkMode: boolean = false;

  // Character set designations
  protected _g0CharacterSet: TDVCharacterSetType = TDVCharacterSetType.USASCII;
  protected _g1CharacterSet: TDVCharacterSetType = TDVCharacterSetType.USASCII;
  protected _g2CharacterSet: TDVCharacterSetType = TDVCharacterSetType.GraphicsI;
  protected _g3CharacterSet: TDVCharacterSetType = TDVCharacterSetType.GraphicsII;
  protected _invokedCharacterSet: number = 0; // 0=G0, 1=G1, 2=G2, 3=G3

  // Composition components
  readonly protectedAreas: TDVProtectedAreas;
  readonly workAreas: TDVWorkAreas;
  readonly messageLEDs: TDVMessageLEDs;
  readonly rectangleOperations: TDVRectangleOperations;
  readonly pushKeys: TDVPushKeys;

  // TDV query/response event
  readonly onResponseReady = new EventEmitter<string>();

  constructor(width: number, height: number, maxScrollback: number = 2000) {
    super(width, height, maxScrollback);
    this.protectedAreas = new TDVProtectedAreas(width, height);
    this.workAreas = new TDVWorkAreas(width, height);
    this.messageLEDs = new TDVMessageLEDs();
    this.rectangleOperations = new TDVRectangleOperations();
    this.pushKeys = new TDVPushKeys();
  }

  override get maxScrollback(): number { return 2000; }

  /** Get the current work area bounds */
  get currentWorkArea(): { left: number; top: number; right: number; bottom: number } {
    return this.workAreas.getCurrentWorkArea();
  }

  /** Check if cursor is in a protected area */
  get isProtectedArea(): boolean {
    return this.protectedAreas.isProtected(this.cursor.row, this.cursor.column);
  }

  /** Get message LED states */
  get messageLEDState(): { clear: boolean; set: boolean; blink: boolean } {
    return this.messageLEDs.getLEDStates();
  }

  /** Character set variant (virtual, overridden by derived classes) */
  override get characterSetVariant(): number { return 0; }
  override set characterSetVariant(_value: number) { /* override in derived */ }

  // ICharacterSetEmulator interface
  getG0CharacterSet(): TDVCharacterSetType { return this._g0CharacterSet; }
  getG1CharacterSet(): TDVCharacterSetType { return this._g1CharacterSet; }
  getG2CharacterSet(): TDVCharacterSetType { return this._g2CharacterSet; }
  getG3CharacterSet(): TDVCharacterSetType { return this._g3CharacterSet; }

  /** Get the currently invoked character set index (0-3) */
  getCurrentCharacterSet(): number { return this._invokedCharacterSet; }

  /** Designate a character set to a G slot */
  setCharacterSet(setIndex: number, type: TDVCharacterSetType): void {
    switch (setIndex) {
      case 0: this._g0CharacterSet = type; break;
      case 1: this._g1CharacterSet = type; break;
      case 2: this._g2CharacterSet = type; break;
      case 3: this._g3CharacterSet = type; break;
    }
  }

  /** Locking shift — invoke a G slot */
  invokeCharacterSet(setIndex: number): void {
    if (setIndex >= 0 && setIndex <= 3) {
      this._invokedCharacterSet = setIndex;
    }
  }

  /** Get the TDVCharacterSetType of the currently invoked G slot */
  getActiveCharacterSetType(): TDVCharacterSetType {
    switch (this._invokedCharacterSet) {
      case 0: return this._g0CharacterSet;
      case 1: return this._g1CharacterSet;
      case 2: return this._g2CharacterSet;
      case 3: return this._g3CharacterSet;
      default: return TDVCharacterSetType.USASCII;
    }
  }

  // --- CSI Sequence Handling ---

  protected override handleCsiSequence(parser: EscapeSequenceParser): void {
    const privateMarker = parser.privateMarker;
    const finalByte = parser.finalByte;

    // Step 1: Check for query/response sequences
    if (this.handleQuerySequence(finalByte, parser)) {
      return;
    }

    // Step 2: Check for ND-specific sequences
    if (this.handleNDSpecificSequence(finalByte, parser)) {
      return;
    }

    // Step 3: Fall through to base handler
    super.handleCsiSequence(parser);
  }

  /** Handle query/response sequences (DA, DSR, CPR, etc.) */
  protected handleQuerySequence(finalByte: number, parser: EscapeSequenceParser): boolean {
    const privateMarker = parser.privateMarker;
    const intermediates = parser.getIntermediates();

    if (finalByte === 0x63) { // 'c' — Device Attributes
      if (privateMarker === 0) {
        // Primary DA
        const response = this.handleDeviceAttributesQuery();
        this.onResponseReady.fire(response);
        this.sendResponse(encodeStr(response));
        return true;
      }
      if (privateMarker === 0x3E) { // '>'
        // Secondary DA
        const response = this.handleSecondaryDeviceAttributesQuery();
        this.onResponseReady.fire(response);
        this.sendResponse(encodeStr(response));
        return true;
      }
    }

    if (finalByte === 0x6E) { // 'n' — DSR
      const param = parser.getParam(0, 0);
      if (param === 6) {
        // CPR (Cursor Position Report)
        const response = this.handleCursorPositionReport();
        this.onResponseReady.fire(response);
        this.sendResponse(encodeStr(response));
        return true;
      }
      if (param === 5) {
        // DSR (Device Status Report)
        const response = this.handleDeviceStatusReportQuery();
        this.onResponseReady.fire(response);
        this.sendResponse(encodeStr(response));
        return true;
      }
    }

    // DECRQM — Mode query
    if (finalByte === 0x70 && privateMarker === 0x3F && intermediates.length === 1 && intermediates[0] === 0x24) {
      const mode = parser.getParam(0, 0);
      const response = this.handleModeQuery(mode);
      this.onResponseReady.fire(response);
      this.sendResponse(encodeStr(response));
      return true;
    }

    return false;
  }

  /** Handle ND-specific CSI sequences */
  protected handleNDSpecificSequence(finalByte: number, parser: EscapeSequenceParser): boolean {
    const privateMarker = parser.privateMarker;
    const intermediates = parser.getIntermediates();

    // SPA/EPA: CSI Ps " q (intermediate 0x22, final byte 0x71)
    if (finalByte === 0x71 && intermediates.length > 0 && intermediates[0] === 0x22) {
      const ps = parser.getParam(0, 0);
      if (ps === 1) {
        // SPA — Start Protected Area at cursor position
        this.protectedAreas.setProtectedArea(this.cursor.row, this.cursor.column);
        return true;
      }
      if (ps === 2) {
        // EPA — End Protected Area at cursor position
        this.protectedAreas.clearProtectedArea(this.cursor.row, this.cursor.column);
        return true;
      }
    }

    // DEC private mode sequences (?Nh / ?Nl)
    if (privateMarker === 0x3F && (finalByte === 0x68 || finalByte === 0x6C)) {
      const enable = finalByte === 0x68;
      return this.handleNDPrivateSequence(finalByte, parser, enable);
    }

    if (intermediates.length > 0) return false;

    // ND rectangle/work area operations
    switch (finalByte) {
      case 0x7A: // 'z' — NDSAR (Set Attribute in Rectangle)
        this.handleSetAttributeInRectangle(parser);
        return true;
      case 0x7B: // '{' — NDAAR (Add Attribute in Rectangle)
        this.handleAddAttributeInRectangle(parser);
        return true;
      case 0x7C: // '|' — NDRAR (Remove Attribute in Rectangle)
        this.handleRemoveAttributeInRectangle(parser);
        return true;
      case 0x7D: // '}' — NDFC (Fill Character in Rectangle)
        this.handleFillCharacterInRectangle(parser);
        return true;
      case 0x7E: // '~' — NDDWA (Define Work Area)
        this.handleDefineWorkArea(parser);
        return true;
      case 0x75: // 'u' — NDSREC (Save Rectangle)
        if (parser.privateMarker === 0) {
          this.handleSaveRectangle(parser);
          return true;
        }
        break;
      case 0x76: // 'v' — NDRREC (Restore Rectangle)
        this.handleRestoreRectangle(parser);
        return true;
    }

    return false;
  }

  /** Handle ND private mode set/reset. Returns true if handled. */
  protected handleNDPrivateSequence(finalByte: number, parser: EscapeSequenceParser, enable: boolean): boolean {
    const paramCount = parser.paramCount;
    for (let i = 0; i < paramCount; i++) {
      const mode = parser.getRawParam(i);
      switch (mode) {
        case 66: this.handle2115CompatibilityMode(enable); return true;
        case 67: this.smoothScrollMode = enable; return true;
        case 68: this.blinkMode = enable; return true;
        case 69: this.enhancedBlinkMode = enable; return true;
      }
    }
    // Also let the base DEC private mode handler run
    return false;
  }

  // --- ND Rectangle/Work Area Operations ---

  /**
   * The rectangle of NDSAR, NDAAR, NDRAR and NDFC, CSI l1 ; c1 ; l2 ; c2 ; a1 ; ... an, counted from
   * 1 in the sequence and from 0 here, with what follows the corners. No parameters at all is the
   * work area; one to three, or a second corner above or left of the first, are ignored (null).
   */
  private readRectangle(parser: EscapeSequenceParser): {
    left: number; top: number; right: number; bottom: number; rest: number[];
  } | null {
    const p = this.rawParams(parser);
    if (p.length === 0) return { ...this.workAreas.getCurrentWorkArea(), rest: [] };
    if (p.length < 4) return null;
    const top = Math.max(0, p[0] - 1);
    const left = Math.max(0, p[1] - 1);
    const bottom = Math.max(0, p[2] - 1);
    const right = Math.max(0, p[3] - 1);
    if (bottom < top || right < left) return null;
    return { left, top, right, bottom, rest: p.slice(4) };
  }

  private rawParams(parser: EscapeSequenceParser): number[] {
    const params: number[] = [];
    for (let i = 0; i < parser.paramCount; i++) params.push(parser.getRawParam(i));
    return params;
  }

  protected handleSetAttributeInRectangle(parser: EscapeSequenceParser): void {
    const r = this.readRectangle(parser);
    if (!r) return;
    this.rectangleOperations.setAttributeInRectangle(
      this.buffer, r.rest, r.left, r.top, r.right, r.bottom);
  }

  protected handleAddAttributeInRectangle(parser: EscapeSequenceParser): void {
    const r = this.readRectangle(parser);
    if (!r) return;
    this.rectangleOperations.addAttributeInRectangle(
      this.buffer, r.rest, r.left, r.top, r.right, r.bottom);
  }

  protected handleRemoveAttributeInRectangle(parser: EscapeSequenceParser): void {
    const r = this.readRectangle(parser);
    if (!r) return;
    this.rectangleOperations.removeAttributeInRectangle(
      this.buffer, r.rest, r.left, r.top, r.right, r.bottom);
  }

  protected handleFillCharacterInRectangle(parser: EscapeSequenceParser): void {
    const r = this.readRectangle(parser);
    // ND-1200 5.43 does not say how a string of characters is laid out; a string draws nothing
    if (!r || r.rest.length > 1) return;
    const character = r.rest.length === 0 ? 0x20 : r.rest[0];
    this.rectangleOperations.fillCharacterInRectangle(
      this.buffer, character, r.left, r.top, r.right, r.bottom);
  }

  protected handleDefineWorkArea(parser: EscapeSequenceParser): void {
    const p = this.rawParams(parser);
    if (p.length === 0) {
      this.workAreas.clear();
      return;
    }
    if (p.length < 4) return;
    const row1 = Math.max(0, p[0] - 1);
    const col1 = Math.max(0, p[1] - 1);
    const row2 = Math.max(0, p[2] - 1);
    const col2 = Math.max(0, p[3] - 1);
    if (row2 < row1 || col2 < col1) return;
    this.workAreas.defineWorkArea(col1, row1, col2, row2);
  }

  protected handleSaveRectangle(parser: EscapeSequenceParser): void {
    const p = this.rawParams(parser);
    if (p.length < 4) return;
    this.rectangleOperations.saveRectangle(this.buffer,
      Math.max(0, p[1] - 1), Math.max(0, p[0] - 1), Math.max(0, p[3] - 1), Math.max(0, p[2] - 1));
  }

  protected handleRestoreRectangle(parser: EscapeSequenceParser): void {
    const p = this.rawParams(parser);
    if (p.length < 2) return;
    this.rectangleOperations.restoreRectangle(
      this.buffer, Math.max(0, p[1] - 1), Math.max(0, p[0] - 1));
  }

  // --- ESC Sequence Handling ---

  protected override handleEscapeSequence(parser: EscapeSequenceParser): void {
    const finalByte = parser.finalByte;
    const intermediates = parser.getIntermediates();

    if (intermediates.length === 0) {
      // ESC Z — Terminal Identification
      if (finalByte === 0x5A) {
        const response = this.handleTerminalIdentification();
        this.onResponseReady.fire(response);
        this.sendResponse(encodeStr(response));
        return;
      }
    }

    // ESC # sequences (double-width/height)
    if (intermediates.length === 1 && intermediates[0] === 0x23) {
      this.handleDoubleWidthHeight(finalByte);
      return;
    }

    super.handleEscapeSequence(parser);
  }

  protected override handleEscapeWithIntermediates(finalByte: number, intermediates: number[]): void {
    if (intermediates.length === 1) {
      const intermediate = intermediates[0];

      // ESC # 3/4/5/6 — double-width/height
      if (intermediate === 0x23) {
        this.handleDoubleWidthHeight(finalByte);
        return;
      }

      // TDV character set designation (ESC ( 0-9, ESC ) 0-9)
      // ESC ( 0 designates USASCII to G0 (charset type 0).
      // ESC ( B (VT100 US ASCII) falls through to base class for VT100 compat.
      if (intermediate === 0x28 || intermediate === 0x29) {
        const gxIndex = intermediate === 0x28 ? 0 : 1;
        if (finalByte >= 0x30 && finalByte <= 0x39) {
          const setType = (finalByte - 0x30) as TDVCharacterSetType;
          this.setCharacterSet(gxIndex, setType);
          return;
        }
      }
    }

    super.handleEscapeWithIntermediates(finalByte, intermediates);
  }

  // --- Character set mapping override ---

  protected override applyCharacterSetMapping(codepoint: number, _charSet: number): number {
    // TDV uses bitmap fonts with FontNumber-based glyph selection, not Unicode mapping.
    return codepoint;
  }

  // --- Query/Response methods (virtual, overridden by derived) ---

  protected handleDeviceAttributesQuery(): string {
    return '\x1b[?1;2c';
  }

  protected handleSecondaryDeviceAttributesQuery(): string {
    return '\x1b[>1;0;0c';
  }

  protected handleCursorPositionReport(): string {
    return `\x1b[${this.cursor.row + 1};${this.cursor.column + 1}R`;
  }

  protected handleDeviceStatusReportQuery(): string {
    return '\x1b[0n';
  }

  protected handleTerminalIdentification(): string {
    return '\x1b[?1;0c';
  }

  protected handleModeQuery(mode: number): string {
    const state = this.getModeState(mode);
    return `\x1b[?${mode};${state}$y`;
  }

  /**
   * The DECRPM value of a DEC private mode: 1 set, 2 reset, 0 not recognised. The numbers are DEC's;
   * no TDV manual describes the request.
   */
  protected getModeState(mode: number): number {
    const style = this.cursor.style;
    switch (mode) {
      case 1: return this.applicationCursorKeys ? 1 : 2;
      case 5: return this.reverseVideoMode ? 1 : 2;
      case 6: return this.originMode ? 1 : 2;
      case 7: return this.autoWrapMode ? 1 : 2;
      case 12:
        return style === CursorStyle.BlinkingBlock || style === CursorStyle.BlinkingUnderline
          || style === CursorStyle.BlinkingBar ? 1 : 2;
      case 25: return this.cursor.visible ? 1 : 2;
      case 47:
      case 1047:
      case 1049: return this.buffer.isUsingAlternateBuffer ? 1 : 2;
      case 1048: return 2;
      default: return 0;
    }
  }

  // --- 2115 Compatibility Mode (virtual) ---
  protected handle2115CompatibilityMode(_enable: boolean): void {
    // Overridden by derived classes
  }

  protected get2115CompatibilityMode(): boolean {
    return false;
  }

  // --- Scroll overrides ---

  protected override scrollUp(): void {
    super.scrollUp();
  }

  protected override scrollDown(): void {
    super.scrollDown();
  }

  // --- Helper methods for 2115 compatibility ---

  eraseCurrentLine(): void {
    this.buffer.clearToEndOfLine(this.cursor.row, this.cursor.column);
  }

  erasePage(): void {
    this.buffer.clear();
  }

  rollUp(): void {
    this.scrollUp();
  }

  rollDown(): void {
    this.scrollDown();
  }

  cursorToStartOfLine(): void {
    this.cursor.column = 0;
  }

  cursorHome(): void {
    this.cursor.home();
  }

  /** Check if cursor is in the work area */
  isCursorInWorkArea(): boolean {
    return this.workAreas.isInWorkArea(this.cursor.row, this.cursor.column);
  }

  /** Check if cursor is in a protected area */
  isCursorInProtectedArea(): boolean {
    return this.protectedAreas.isProtected(this.cursor.row, this.cursor.column);
  }

  /** Program a PUSH key */
  programPushKey(keyNumber: number, sequence: string): void {
    this.pushKeys.programKey(keyNumber, sequence);
  }

  /** Execute a programmed PUSH key */
  executePushKey(keyNumber: number): void {
    const seq = this.pushKeys.getKeySequence(keyNumber);
    if (seq) {
      this.processData(encodeStr(seq));
    }
  }

  /** Set message LED state */
  setMessageLED(type: TDVMessageLEDType, state: boolean): void {
    this.messageLEDs.setLED(type, state);
  }

  override getTerminalType(): string { return 'TDV'; }
  override getTerminalCapabilities(): string { return 'TDV'; }

  /** Get available ISO 646 variants (virtual) */
  getAvailableCharacterSetVariants(): { value: number; description: string }[] {
    return [];
  }

  /** Get ISO 646 language code (virtual) */
  getISO646LanguageCode(): string | null {
    return null;
  }

  /** Get the parser (for input processing) */
  getParser(): EscapeSequenceParser {
    return this.parser;
  }
}

/** Encode a string as ASCII bytes */
function encodeStr(str: string): Uint8Array {
  const arr = new Uint8Array(str.length);
  for (let i = 0; i < str.length; i++) {
    arr[i] = str.charCodeAt(i);
  }
  return arr;
}
