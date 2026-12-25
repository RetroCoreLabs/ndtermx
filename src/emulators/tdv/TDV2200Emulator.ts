/**
 * TDV2200 terminal emulator.
 * Extends TDVEmulatorBase with ISO 646 variants, graphics extension,
 * character set management, and 2115 compatibility.
 * Port of C# TDV2200Emulator.
 */

import { TDVMessageLampState } from './components/TDVMessageLEDs';
import { TDVEmulatorBase } from './TDVEmulatorBase';
import { EscapeSequenceParser } from '../../parser/EscapeSequenceParser';
import { TDV2200ISO646Variant } from './TDV2200ISO646Variant';
import { TDVISO646VariantHandler } from './components/TDVISO646VariantHandler';
import { TDVCharacterSetManager } from './components/TDVCharacterSetManager';
import { TDV2115CompatibilityHandler } from './components/TDV2115CompatibilityHandler';
import { TDVInputProcessor } from './components/TDVInputProcessor';
import { TDVDCSHandler } from './components/TDVDCSHandler';
import { TDVCharacterSetType, CHARSET_TYPE_TO_FONTNUM } from './components/TDVCharacterSets';
import { LINE_SIZE_ATTRIBUTES } from '../TerminalEmulatorBase';
import { TerminalCell } from '../../buffer/TerminalCell';
import { TerminalColor } from '../../buffer/TerminalColor';
import { CharacterAttributes } from '../../buffer/CharacterAttributes';
import { ParserState } from '../../parser/ParserState';
import { PAGE_FONT_FIRST } from '../../fonts/FontTDV2200';
import { NATIONAL_POSITIONS, NATIONAL_STORE, PRINTER_TABLE } from './TDV2200NationalStore';

/** ESC [ 4 i, the end of the printer relay (9 S firmware findings, CSI p i). */
const RELAY_END = Uint8Array.of(0x1B, 0x5B, 0x34, 0x69);

export class TDV2200Emulator extends TDVEmulatorBase {
  /** The page of the next character after ESC A to ESC L: 1 to 3, 0 none. */
  private _pendingPage = 0;

  /**
   * The printer: print screen (CSI i), the relay (CSI 5 i) and Printer Mode Log hand it bytes.
   * True when it took them. Null, or false, is a printer that takes nothing: the terminal then
   * reads no host bytes until the CLEAR key, as the real one waits on its printer (U32 99C6).
   * The C library's print callback (c/include/retroterm/rt_term.h, RtCallbacks).
   */
  printer: ((data: Uint8Array) => boolean) | null = null;
  /**
   * The Printer Mode set-up (5F28): 0 Local/Rem., 1 Remote, 2 Log. In Log every row is printed as
   * the cursor leaves it and CSI i is ignored. CSI 69 h steps one choice up and stays at Log,
   * CSI 69 l goes back to Local/Rem. (table 91BA, 9 S findings; tdv_modes.c mode 69).
   */
  printerMode = 0;
  /**
   * The Printer Form-feed set-up (5F2F): 0 None, 1 Before, 2 After, 3 Both; print screen sends a
   * form feed before the screen with bit 0 and after it with bit 1. CSI 72 h steps, CSI 72 l
   * goes back to None (table 91BA, 9 S findings; tdv_modes.c mode 72).
   */
  printerFormFeed = 0;
  /** The printer took nothing: host bytes wait in _waiting for the CLEAR key (print_waiting). */
  private _printWaiting = false;
  private _waiting: number[] = [];
  /** CSI 5 i is in force: every host byte goes to the printer until ESC [ 4 i (relay_on). */
  private _relayOn = false;
  /** How many bytes of ESC [ 4 i the relay has matched so far (relay_held). */
  private _relayHeld = 0;
  /** What ESC A to ESC L add to the next character's byte: 0, 40h, 80h or C0h. */
  private _pendingPageAdd = 0;
  /**
   * 0 the set-up choice, or n of the last CSI n U (1-16), national column n - 1 (RAM 5821,
   * U93 34F0); the C library's national_choice in c/src/term_internal.h.
   */
  private _nationalChoice = 0;

  // Component handlers
  private readonly _iso646Handler: TDVISO646VariantHandler;
  private readonly _characterSetManager: TDVCharacterSetManager;
  private readonly _compatibilityHandler: TDV2115CompatibilityHandler;
  private readonly _inputProcessor: TDVInputProcessor;
  private readonly _dcsHandler: TDVDCSHandler;

  // Graphics and Tektronix extensions
  private _hasGraphicsExtension: boolean = false;
  private _lampString: boolean = false;
  private _lampBytes: number[] = [];
  private _isTektronixMode: boolean = false;

  /**
   * The CR / CRLF set-up switch: true makes a host CR go to column 0 of the next row. CSI 32 h
   * sets it and CSI 32 l clears it. Measured on the TDV 2200/9 S firmware, 22 December 2026
   * (measured-cr-lf-so-csi-x-2026-12-22.txt in the C# RetroTerm repository, (b) and (c); the C
   * library's sw.cr_is_crlf).
   */
  crIsCrlf: boolean = false;

  /**
   * The Roll/Page set-up switch (5F29): false is Roll, true is Page. CSI 47 h sets Page and
   * CSI 47 l Roll; on the TDV 2200 mode 47 is this switch, not an alternate screen. In Page a line
   * feed on the bottom row, also the one a CR makes with the CRLF set-up, does not roll the page,
   * and a character in the last column of the bottom row does not wrap. Measured on the TDV
   * 2200/9 S firmware on 23 December 2026 (case 2.1 of measured-open-cases-2026-12-23.txt in the
   * C# RetroTerm repository: CSI 47 h sets 5F29 to 01, CR on row 25 with CRLF does not roll); the
   * C library's sw.page_mode in c/src/tdv_modes.c and line_feed and cursor_right in
   * c/src/tdv2200.c.
   */
  pageMode: boolean = false;

  /**
   * The Clear Lamps set-up (5F20): 0 Both, 1 Key, 2 Syn. CSI 61 h steps it up and stays at Syn,
   * CSI 61 l sets Both (step() and mode 61 in c/src/tdv_modes.c). SYN puts lamps 1 to 3 out with
   * Both or Syn, the CLEAR key (clearKey) with Both or Key; lamp 4 is never put out. Measured on
   * the TDV 2200/9 S firmware on 23 December 2026 (case 5 of measured-open-cases-2026-12-23.txt
   * in the C# RetroTerm repository; it boots at Both, 5F20 = 00). A set-up switch, so a reset
   * keeps it, as crIsCrlf.
   */
  clearLamps: number = 0;

  /**
   * Graphic Rendition Mode: 0 Attribute, 1 Underline, 2 SGR; CSI 62 h steps it up, CSI 62 l sets
   * 0, as the C library's tdv_modes.c. Only state B (SGR) is modelled here, so it starts at 2, and
   * only the erase that a change brings is carried out: the renditions of modes 0 and 1 are not.
   */
  private _grm = 2;

  /**
   * SO came and SI has not yet, with Graphic Rendition Attr. or Underline (shift_code in
   * c/src/tdv2200.c, 2215 4.2.3). In Attr. each byte 20h-7Eh is then an attribute mark; in
   * Underline the characters take the UR rendition. In SGR, SO and SI keep their G1 / G0 meaning.
   */
  private _soActive = false;

  /**
   * The Underline Representation set-up (5F2C, mode 56): 0 to 13, the 14 renditions of 2215 8.7.1
   * note 3; CSI 56 h steps it up and stays at 13, CSI 56 l sets 0 (tdv.ur in c/src/tdv_modes.c).
   */
  private _ur = 0;

  constructor(width: number = 80, height: number = 24, maxScrollback: number = 1000) {
    super(width, height, maxScrollback);
    this._iso646Handler = new TDVISO646VariantHandler();
    this._characterSetManager = new TDVCharacterSetManager(this);
    this._compatibilityHandler = new TDV2115CompatibilityHandler(this);
    this._inputProcessor = new TDVInputProcessor(
      this, this._iso646Handler, this._characterSetManager, this._compatibilityHandler,
    );
    this._dcsHandler = new TDVDCSHandler();

    this.parser.onDcsHook = (parser) => this.startLampString(parser);
    this.parser.onDcsByte = (b) => this.addLampByte(b);
    this.parser.onDcsUnhook = () => this.endLampString();

    // CR or LF inside ESC [ does not act and ends the sequence; what follows is drawn as text.
    // Measured on the 9 S firmware with Extended Control on (log (d), set-ups B CR and B CRLF).
    // The C library ends the sequence on every control (2215 7.9.3); only CR and LF are measured.
    const ending: boolean[] = new Array<boolean>(32).fill(false);
    ending[0x0D] = true;
    ending[0x0A] = true;
    this.parser.csiEndingControls = ending;

    // Set default character sets
    this._g0CharacterSet = TDVCharacterSetType.USASCII;
    this._g1CharacterSet = TDVCharacterSetType.USASCII;
    this._g2CharacterSet = TDVCharacterSetType.GraphicsI;
    this._g3CharacterSet = TDVCharacterSetType.GraphicsII;
  }

  // --- Properties ---

  override get maxScrollback(): number { return 10000; }
  get is2115CompatibilityMode(): boolean { return this._compatibilityHandler.is2115CompatibilityMode; }
  get videoOn(): boolean { return this._compatibilityHandler.videoOn; }
  get leds(): boolean[] { return this._compatibilityHandler.leds; }
  get hasGraphicsExtension(): boolean { return this._hasGraphicsExtension; }
  get isTektronixMode(): boolean { return this._isTektronixMode; }
  get currentISO646Variant(): TDV2200ISO646Variant { return this._iso646Handler.currentISO646Variant; }

  override get characterSetVariant(): number { return this._iso646Handler.currentISO646Variant; }
  override set characterSetVariant(value: number) {
    this._iso646Handler.setVariant(value as TDV2200ISO646Variant);
  }

  // --- Reset ---

  override resetToInitialState(): void {
    super.resetToInitialState();
    this._g0CharacterSet = TDVCharacterSetType.USASCII;
    this._g1CharacterSet = TDVCharacterSetType.USASCII;
    this._g2CharacterSet = TDVCharacterSetType.GraphicsI;
    this._g3CharacterSet = TDVCharacterSetType.GraphicsII;
    this._invokedCharacterSet = 0;
    if (this._iso646Handler) this._iso646Handler.reset();
    this._nationalChoice = 0;
    this._printWaiting = false;
    this._waiting = [];
    this._relayOn = false;
    this._relayHeld = 0;
    this._grm = 2;
    this._soActive = false;
    this._ur = 0; // the C library's reset clears tdv, ur with it (c/src/term.c)
    if (this._characterSetManager) this._characterSetManager.reset();
    if (this._compatibilityHandler) this._compatibilityHandler.reset();
    if (this._dcsHandler) this._dcsHandler.reset();
    if (this.messageLEDs) this.messageLEDs.clear();
    this._hasGraphicsExtension = false;
    this._isTektronixMode = false;
  }

  // --- Control Character Handling ---

  protected override handleExecute(control: number): void {
    // Check DLE mode for binary cursor positioning
    if (this._compatibilityHandler.isDLEMode) {
      this._compatibilityHandler.handleDLEByte(control);
      return;
    }

    // Check 2115 compatibility mode
    if (this._compatibilityHandler.is2115CompatibilityMode) {
      if (this._compatibilityHandler.processTDV2115ControlCharacter(control)) {
        return;
      }
    }

    // Handle SO/SI for G0/G1 switching
    switch (control) {
      case 0x0D: // CR, and with the CRLF set-up a line feed after it (log (b))
        this.cursor.carriageReturn();
        if (this.crIsCrlf) {
          this.logRow(); // Printer Mode Log, U93 25A8
          this.handleLineFeed();
        }
        return;
      case 0x0A: // LF and FF: Printer Mode Log prints the row first (U93 257F, 259A -> 9587)
      case 0x0C:
        this.logRow();
        break;
      case 0x02: // STX: the video off, the whole picture blank; screen memory and cursor kept
      case 0x03: // ETX: the video on. Measured on the 9 S firmware, 23 December 2026, case 3
        this._compatibilityHandler.setVideoOn(control === 0x03);
        return;
      case 0x07: // BEL: 2508 sounds the bell only with the Bell set-up On (5F16 = 0, 1061)
        if (this.bellOff) return;
        break;
      case 0x16: // SYN: lamps 1 to 3 out with Clear Lamps Both or Syn, lamp 4 kept, case 5
        if (this.clearLamps !== 1) this.lampsOneToThreeOut(); // Key: only the CLEAR key does it
        return;
      case 0x0E: // SO — Shift Out to G1; in Attr. and Underline the start of marks or underline
        if (this._grm !== 2) {
          this._soActive = true; // shift_code, 2215 4.2.3
          return;
        }
        this._invokedCharacterSet = 1;
        return;
      case 0x0F: // SI — Shift In to G0; in Attr. and Underline the end of SO
        if (this._grm !== 2) {
          this._soActive = false;
          return;
        }
        this._invokedCharacterSet = 0;
        return;
    }

    super.handleExecute(control);
  }

  // --- ESC Sequence Handling ---

  protected override handleEscapeSequence(parser: EscapeSequenceParser): void {
    const finalByte = parser.finalByte;
    const intermediates = parser.getIntermediates();

    if (intermediates.length === 0) {
      switch (finalByte) {
        case 0x51: // ESC Q — Exit 2115 compatibility mode
          this._compatibilityHandler.set2115CompatibilityMode(false);
          return;
        case 0x4E: // ESC N — SS2 (Single Shift to G2)
          this._characterSetManager.activateSS2();
          return;
        case 0x4F: // ESC O — SS3 (Single Shift to G3)
          this._characterSetManager.activateSS3();
          return;
        case 0x6E: // ESC n — LS2 (Locking Shift to G2)
          this._invokedCharacterSet = 2;
          return;
        case 0x6F: // ESC o — LS3 (Locking Shift to G3)
          this._invokedCharacterSet = 3;
          return;
      }
      // ESC A to ESC L. With Extended Control on, the next character is drawn as ROM picture
      // page x 100h + its stored byte: page 1 for A-D, 2 for E-H, 3 for I-L, byte
      // (c - 20h) + 40h x (letter mod 4) (spec/tdv2200/host-sequences.json B-esc-41 to B-esc-4C;
      // TDV 2200/9 S User's Guide figure 10.1; the C library's c/src/tdv2200.c, select_page).
      // In 2115 operation (Extended Control off) the letter is drawn as text (A-esc-41).
      if (finalByte >= 0x41 && finalByte <= 0x4C) {
        if (this._compatibilityHandler.is2115CompatibilityMode) {
          this.handleCharacter(finalByte);
        } else {
          const index = finalByte - 0x41;
          this._pendingPage = Math.floor(index / 4) + 1;
          this._pendingPageAdd = (index % 4) * 0x40;
        }
        return;
      }
    }

    // ESC % X — ISO 646 variant selection
    if (intermediates.length === 1 && intermediates[0] === 0x25) {
      this._iso646Handler.startExpectingVariant();
      if (this._iso646Handler.handleVariantSelection(finalByte)) {
        this._nationalChoice = 0; // the national column follows the new choice
      }
      return;
    }

    super.handleEscapeSequence(parser);
  }

  // --- CSI Sequence Handling ---

  /**
   * The Margin Bell switch (mode 54 MB): on by default, CSI 54 l on and CSI 54 h off (2215 8.7.1),
   * as measured on the TDV 2200/9 S firmware on 23 December 2026.
   */
  marginBell = true;

  /**
   * The Bell set-up (5F16: On, Off): true is Off, and BEL rings nothing (2508, 1061; a ROM reading,
   * TDV2200-9S-FIRMWARE-FINDINGS.md in the C# RetroTerm repository). A fresh 9 S shows On
   * (measured-cr-lf-so-csi-x-2026-12-22.txt, menu page 1 row 3). There is no SM / RM number for it
   * (table 91BA), so only the program sets it, as the C library's sw.bell_off. Whether Off also
   * stops the margin bell is only in the TDV 2215 manual (4.2.2), not read or measured on the 2200,
   * so the margin bell does not look at it here.
   */
  bellOff = false;

  /** SM / RM: mode 32 is the CR / CRLF set-up switch (log (c)); the rest as the base. */
  protected override handleStandardMode(parser: EscapeSequenceParser, enable: boolean): void {
    for (let i = 0; i < parser.paramCount; i++) {
      if (parser.getRawParam(i) === 32) this.crIsCrlf = enable;
      if (parser.getRawParam(i) === 47) this.pageMode = enable;
      if (parser.getRawParam(i) === 54) this.marginBell = !enable; // 2215 8.7.1: RM on, SM off
      if (parser.getRawParam(i) === 69) this.printerMode = enable ? Math.min(this.printerMode + 1, 2) : 0;
      if (parser.getRawParam(i) === 72) this.printerFormFeed = enable ? Math.min(this.printerFormFeed + 1, 3) : 0;
      if (parser.getRawParam(i) === 56) this._ur = enable ? Math.min(this._ur + 1, 13) : 0;
      if (parser.getRawParam(i) === 61) this.clearLamps = enable ? Math.min(this.clearLamps + 1, 2) : 0;
      if (parser.getRawParam(i) === 62) {
        // A change of Graphic Rendition Mode erases the screen and puts the cursor home: CSI 62 l
        // in state B, measured on the 9 S firmware on 23 December 2026 (case 4 of
        // measured-open-cases-2026-12-23.txt in the C# RetroTerm repository)
        const was = this._grm;
        this._grm = enable ? Math.min(this._grm + 1, 2) : 0;
        if (this._grm !== was) {
          // rt_tdv_set_grm: SO ends and the rendition goes back to normal
          this._soActive = false;
          this.currentAttributes = CharacterAttributes.None;
          this.erasePage();
          this.cursorHome();
        }
      }
    }
    super.handleStandardMode(parser, enable);
  }

  /**
   * CSI n X runs on over the row ends and stops after the last row when the count is larger than
   * what is left: no wrap to row 1, not refused, the cursor stays. Measured on the TDV 2200/9 S
   * firmware, 22 December 2026 (CSI 25;70 H CSI 20 X and CSI 24;70 H CSI 100 X, log Q3); the C
   * library's edit_chars in c/src/tdv_edit.c.
   */
  protected override eraseCharacters(row: number, col: number, count: number): void {
    const here = row * this.width + col;
    const end = Math.min(here + count, this.width * this.height);
    for (let at = here; at < end; at++) {
      // Attr.: the erase stops at the first attribute mark (erase_span in c/src/tdv_edit.c)
      if (this._grm === 0 && this.isAttributeMark(Math.floor(at / this.width), at % this.width)) return;
      this.buffer.setCell(Math.floor(at / this.width), at % this.width, TerminalCell.space());
    }
  }

  /** True when the cell is an attribute mark of Graphic Rendition Attr. (SO Y SI). */
  isAttributeMark(row: number, col: number): boolean {
    return this.buffer.getCellRef(row, col).fieldAttribute !== 0;
  }

  /** CSI m only in Graphic Rendition SGR; in Attr. and Underline it is not carried out (rt_tdv_sgr). */
  protected override handleSgr(parser: EscapeSequenceParser): void {
    if (this._grm !== 2) return;
    super.handleSgr(parser);
  }

  /**
   * ED in Attr.: from the cursor, from the start or the whole screen, but only up to the first
   * attribute mark (erase_display and erase_span in c/src/tdv_edit.c). With no mark in the way
   * it is the ordinary erase.
   */
  protected override handleEraseInDisplay(mode: number): void {
    const here = this.cursor.row * this.width + this.cursor.column;
    const last = this.width * this.height - 1;
    if (this._grm !== 0 || mode > 2
      || !this.eraseUpToMark(mode === 0 ? here : 0, mode === 1 ? here : last)) {
      super.handleEraseInDisplay(mode);
    }
  }

  /** EL in Attr.: as ED, inside the cursor's row (erase_line in c/src/tdv_edit.c). */
  protected override handleEraseInLine(mode: number): void {
    const start = this.cursor.row * this.width;
    const here = start + this.cursor.column;
    if (this._grm !== 0 || mode > 2
      || !this.eraseUpToMark(mode === 0 ? here : start, mode === 1 ? here : start + this.width - 1)) {
      super.handleEraseInLine(mode);
    }
  }

  /**
   * Erases the screen positions from to to, both included, if an attribute mark is among them:
   * up to the place before it, and true. False, erasing nothing, when there is no mark, so the
   * caller does its ordinary erase.
   */
  private eraseUpToMark(from: number, to: number): boolean {
    let stop = -1;
    for (let at = from; at <= to; at++) {
      if (this.isAttributeMark(Math.floor(at / this.width), at % this.width)) {
        stop = at;
        break;
      }
    }
    if (stop < 0) return false;
    for (let at = from; at < stop; at++) {
      this.buffer.setCell(Math.floor(at / this.width), at % this.width, TerminalCell.space());
    }
    return true;
  }

  /**
   * The last column ICH and DCH may move in Attr.: the place before the first mark from the cursor
   * on, else the end of the line (shift_end in c/src/tdv_edit.c). Less than the cursor's column
   * when the cursor is on a mark: then nothing moves.
   */
  private shiftEnd(row: number, col: number): number {
    for (let c = col; c < this.width; c++) {
      if (this.isAttributeMark(row, c)) return c - 1;
    }
    return this.width - 1;
  }

  /** ICH; in Attr. only up to the place before a mark (edit_chars, rt_insert_cells). */
  protected override insertCharacters(row: number, col: number, count: number): void {
    if (this._grm !== 0) {
      super.insertCharacters(row, col, count);
      return;
    }
    const end = this.shiftEnd(row, col);
    if (end < col) return;
    const n = Math.min(count, end - col + 1);
    for (let c = end; c >= col + n; c--) this.buffer.setCell(row, c, this.buffer.getCell(row, c - n));
    for (let c = col; c < col + n; c++) this.buffer.setCell(row, c, TerminalCell.space());
  }

  /** DCH; in Attr. only up to the place before a mark (edit_chars, rt_delete_cells). */
  protected override deleteCharacters(row: number, col: number, count: number): void {
    if (this._grm !== 0) {
      super.deleteCharacters(row, col, count);
      return;
    }
    const end = this.shiftEnd(row, col);
    if (end < col) return;
    const n = Math.min(count, end - col + 1);
    for (let c = col; c <= end - n; c++) this.buffer.setCell(row, c, this.buffer.getCell(row, c + n));
    for (let c = end - n + 1; c <= end; c++) this.buffer.setCell(row, c, TerminalCell.space());
  }

  /**
   * IL and DL in Attr. (edit_lines in c/src/tdv_edit.c): nothing on a row with a mark, and the
   * lines move only down to the row before the next row with one. The cursor stays in its column
   * (measured, host-sequences.json B-csi-4C and B-csi-4D). This emulator has no Vertical Editing
   * Mode (mode 7), so the lines always follow the cursor.
   */
  private editLinesInAttributeMode(insert: boolean, count: number): void {
    const row = this.cursor.row;
    if (row < this.scrollTop || row > this.scrollBottom || this.rowHasMark(row)) return;
    let last = this.scrollBottom;
    for (let r = row + 1; r <= last; r++) {
      if (this.rowHasMark(r)) {
        last = r - 1;
        break;
      }
    }
    const n = Math.min(count, last - row + 1);
    if (insert) this.buffer.insertLines(row, n, last);
    else this.buffer.deleteLines(row, n, last);
  }

  private rowHasMark(row: number): boolean {
    for (let c = 0; c < this.width; c++) {
      if (this.isAttributeMark(row, c)) return true;
    }
    return false;
  }

  /**
   * An attribute mark at the cursor (rt_tdv_attribute and attribute_bytes in c/src/tdv2200.c):
   * a blank cell, the rendition by the top three bits of y (2215 figure 4.1: 20h-2Fh low
   * intensity, 30h-3Fh blink, 40h-4Fh inverse, 50h-5Fh underline, 60h-6Fh invisible, 70h-7Eh
   * normal), stored 10h + code (U93 25F2: 2, -, 1, 4, 0Fh, 0) with attribute byte 0Fh. 30h-3Fh go
   * to 2658, which is not read: those keep the stored bytes 0. This emulator keeps only the top
   * two bits of the attribute byte (tdvStored), so the mark itself (fieldAttribute, 1 + the row
   * of figure 4.1) stands for its low six bits 0Fh. The margin bell is checked and the cursor
   * moves on, as for a character.
   */
  private writeMark(y: number): void {
    const index = ((y >>> 4) & 0x07) - 2;
    const code = MARK_CODE[index];
    this.resolveWrap();
    const cell = this.buffer.getCellRef(this.cursor.row, this.cursor.column);
    cell.codepoint = 0x20;
    cell.attributes = MARK_RENDITION[index] | (cell.attributes & LINE_SIZE_ATTRIBUTES);
    cell.foreground = TerminalColor.Default;
    cell.background = TerminalColor.Default;
    cell.fontNumber = 0;
    cell.characterSet = 0;
    cell.tdvNationalByte = -1;
    cell.tdvStored = code < 0 ? 0 : (code | 0x10);
    cell.fieldAttribute = index + 1;
    if (this.marginBell && this.cursor.column === 71 && !cell.doubleWidth) this.onBell.fire();
    if (this.cursor.column < this.width - 1) {
      this.cursor.column = this.cursor.column + 1;
    } else if (this.autoWrapMode) {
      this.cursor.wrapPending = true;
    }
  }

  /**
   * Attr.: every cell takes the rendition of the last mark before it, over the row ends; the
   * cells before the first mark are normal (rt_tdv_refresh_fields in c/src/tdv_edit.c). The C
   * library runs it after a piece of host data that changed a cell; every change of a cell there
   * marks the fields to be worked out again, so this is run after every piece in Attr.
   */
  private refreshFields(): void {
    let attrs: number = CharacterAttributes.None;
    for (let row = 0; row < this.height; row++) {
      for (let col = 0; col < this.width; col++) {
        const cell = this.buffer.getCellRef(row, col);
        if (cell.fieldAttribute !== 0) attrs = MARK_RENDITION[cell.fieldAttribute - 1];
        cell.attributes = attrs | (cell.attributes & LINE_SIZE_ATTRIBUTES);
      }
    }
  }

  protected override handleCsiSequence(parser: EscapeSequenceParser): void {
    const privateMarker = parser.privateMarker;
    const finalByte = parser.finalByte;

    // Step 1: Check for query/response sequences
    if (this.handleQuerySequence(finalByte, parser)) return;

    // Step 2: Handle ND private modes
    if (privateMarker === 0x3F && (finalByte === 0x68 || finalByte === 0x6C)) {
      const enable = finalByte === 0x68;
      const paramCount = parser.paramCount;
      for (let i = 0; i < paramCount; i++) {
        const mode = parser.getRawParam(i);
        if (mode === 40) {
          this._compatibilityHandler.set2115CompatibilityMode(enable);
          return;
        }
      }
    }

    // IL and DL in Graphic Rendition Attr.: bounded by the attribute marks
    if (this._grm === 0 && privateMarker === 0 && parser.getIntermediates().length === 0
      && (finalByte === 0x4C || finalByte === 0x4D)) {
      this.editLinesInAttributeMode(finalByte === 0x4C, parser.getParam(0, 1));
      return;
    }

    // Step 3: Handle TDV2200-specific sequences
    if (this.handleTDV2200Sequence(finalByte, parser)) return;

    // Step 4: Handle ND-specific sequences
    if (this.handleNDSpecificSequence(finalByte, parser)) return;

    // Step 5: Fall through to base handler
    super.handleCsiSequence(parser);
  }

  /** Handle TDV2200-specific CSI sequences */
  private handleTDV2200Sequence(finalByte: number, parser: EscapeSequenceParser): boolean {
    // DECSCA (CSI Ps " q) and DECSCUSR (CSI Ps SP q) have these final bytes with an intermediate
    if (parser.getIntermediates().length > 0) return false;

    switch (finalByte) {
      case 0x3C: // '<' — NDVIDEO (Alpha/Graphics toggle)
        this.handleVideoToggle(parser);
        return true;
      case 0x3E: // '>' — Mode control
        this.handleModeControl(parser);
        return true;
      case 0x70: // 'p' — NDLIWA (Insert Lines in Work Area)
        this.handleInsertLinesInWorkArea(parser);
        return true;
      case 0x71: // 'q' — NDDLWA (Delete Lines in Work Area)
        this.handleDeleteLinesInWorkArea(parser);
        return true;
      case 0x73: // 's' — NDICHE (Insert Characters with Extent)
        if (parser.privateMarker === 0) {
          this.handleInsertCharactersWithExtent(parser);
          return true;
        }
        return false;
      case 0x74: // 't' — NDDCHE (Delete Characters with Extent)
        this.handleDeleteCharactersWithExtent(parser);
        return true;
      case 0x55: // 'U' — national set
        if (parser.privateMarker !== 0) return false;
        this.handleNationalCommand(parser);
        return true;
      case 0x69: // 'i' — print the screen, or the printer relay
        if (parser.privateMarker !== 0) return false;
        this.printCommand(parser);
        return true;
      case 0x52: // 'R' — lamps off
        return this.handleLamps(parser, TDVMessageLampState.Off);
      case 0x53: // 'S' — lamps on
        return this.handleLamps(parser, TDVMessageLampState.Lit);
      case 0x54: // 'T' — lamps blinking
        return this.handleLamps(parser, TDVMessageLampState.Blinking);
    }
    return false;
  }

  /**
   * CSI n U, U93 34F0: 20 puts the set-up choice back (3504), 1 to 16 choose national column
   * n - 1 (34FD), 17 and up are dropped (34FA). 0 stores FFh in the firmware (34FD); what the
   * terminal then does is not read, so it is not carried out (the C library reports it).
   */
  private handleNationalCommand(parser: EscapeSequenceParser): void {
    const n = parser.getParam(0, 0);
    if (n === 20) this._nationalChoice = 0;
    else if (n >= 1 && n <= 16) this._nationalChoice = n;
  }

  /**
   * The national column (RAM 5821): the place of a nationality in the set-up list of Terminal
   * Nationality (5F36: Norwegian 0, Danish 1, Swedish 2, SDS 3, USASCII 4, French 5, German 6,
   * English 7, FAO 8, Swiss 9, Finnish 10, Icelandic 11). Here the set-up choice is the ESC %
   * display set. The C library's national_column in c/src/tdv2200.c.
   */
  private nationalColumn(): number {
    if (this._nationalChoice !== 0) return this._nationalChoice - 1;
    switch (this._iso646Handler.currentISO646Variant) {
      case TDV2200ISO646Variant.Norwegian: return 0;
      case TDV2200ISO646Variant.Swedish: return 2;
      case TDV2200ISO646Variant.German: return 6;
      default: return 4;
    }
  }

  /**
   * CSI n ; ... S, T and R: lamps on, blinking and off. TDV 2200/9 S firmware, Rev. Lev. 22, at 3527,
   * 3595 and 355E: the numbers go last to first, 9 and higher end the sequence; R with no number or
   * 0 is all lamps, S and T do nothing with it. Nothing scrolls. 5 to 8 have no lamp here.
   */
  private handleLamps(parser: EscapeSequenceParser, state: TDVMessageLampState): boolean {
    if (parser.privateMarker !== 0) return false;
    for (let i = Math.max(parser.paramCount, 1) - 1; i >= 0; i--) {
      const lamp = parser.getParam(i, 0);
      if (lamp > 8) break;
      if (lamp !== 0 || state === TDVMessageLampState.Off) this.messageLEDs.setState(lamp, state);
    }
    return true;
  }

  // --- DCS L n s ST: lamp n, 1 to 4, off (0), on (1) or blinking (2); the firmware at 8B9E ---

  private startLampString(parser: EscapeSequenceParser): void {
    this._lampBytes = [];
    this._lampString = parser.finalByte === 0x4C && parser.paramCount === 0
      && parser.privateMarker === 0;
  }

  /** What follows a wrong n is ordinary input; a byte other than ESC after s is taken and ends it */
  private addLampByte(b: number): boolean {
    if (!this._lampString) return true;
    const length = this._lampBytes.length;
    if (length >= 2 || (length === 0 && (b < 0x31 || b > 0x34))) return false;
    this._lampBytes.push(b);
    return true;
  }

  private endLampString(): void {
    if (this._lampString && this._lampBytes.length === 2) {
      const state = this._lampBytes[1] - 0x30;
      if (state >= 0 && state <= 2) this.messageLEDs.setState(this._lampBytes[0] - 0x30, state);
    }
    this._lampString = false;
  }

  // --- Character Handling ---

  /**
   * The byte the TDV 2200/9 S stores for a national position (# $ % & ' @ [ \ ] ^ _ ` { | } ~)
   * of the main set (fonts 0 and 5 to 7), drawn as ROM picture 100h + the byte; -1 for any other
   * character. The table at U93 2A2C by position and national column (2B2C); after ESC N bit 7
   * is set, after ESC O 30-4F become 80-9F and 50-6F become 00-1F (U93 28D1). The C library's
   * store_bytes in c/src/tdv2200.c, which rt_font_glyph draws by.
   */
  private nationalStoredByte(codepoint: number, shift: number, fontNumber: number): number {
    if (fontNumber !== 0 && (fontNumber < 5 || fontNumber > 7)) return -1;
    const byte = (codepoint < 0x100 ? codepoint : 0x3F) & 0x7F;
    const at = byte >= 0x20 ? NATIONAL_POSITIONS.indexOf(String.fromCharCode(byte)) : -1;
    if (at < 0) return -1;
    let stored = NATIONAL_STORE[at][this.nationalColumn()];
    if (shift === 2) stored |= 0x80;
    if (shift === 3 && byte >= 0x30 && byte <= 0x6F) stored = byte < 0x50 ? byte + 0x50 : byte - 0x50;
    return stored;
  }

  /**
   * The two bytes the TDV 2200/9 S stores for a written character, as store_bytes in the C
   * library's c/src/tdv2200.c (measured, spec/tdv2200/host-sequences.json): the 7-bit byte on the
   * main page; a national position as its byte in the national store table, on page 1; bit 7 set
   * after ESC N; 30-4F as 80-9F and 50-6F as 00-1F after ESC O (U93 28D1); after ESC A to ESC L
   * the byte - 20h + 40h x (n mod 4) on page n / 4 + 1 (select_page). Bits 0-7 the byte, 8-9 the
   * page; read before handleCharacter clears the page of ESC A to ESC L.
   */
  private storedBytes(codepoint: number, shift: number): number {
    const raw = codepoint < 0x100 ? codepoint : 0x3F;
    const byte = raw & 0x7F;
    const at = byte >= 0x20 ? NATIONAL_POSITIONS.indexOf(String.fromCharCode(byte)) : -1;
    let char = byte;
    let page = 0;
    if (at >= 0) {
      char = NATIONAL_STORE[at][this.nationalColumn()];
      page = 1;
    }
    if (shift === 2) char |= 0x80;
    if (shift === 3 && byte >= 0x30 && byte <= 0x6F) char = byte < 0x50 ? byte + 0x50 : byte - 0x50;
    if (this._pendingPage > 0) {
      char = ((raw - 0x20) + this._pendingPageAdd) & 0xFF;
      page = this._pendingPage;
    }
    return (page << 8) | (char & 0xFF);
  }

  protected override handleCharacter(codepoint: number): void {
    // Attr. between SO and SI: every byte 20h-7Eh is an attribute mark (rt_tdv_print)
    if (this._grm === 0 && this._soActive && codepoint >= 0x20 && codepoint <= 0x7E) {
      this.writeMark(codepoint);
      return;
    }
    // Save cursor position before writing
    const row = this.cursor.row;
    const col = this.cursor.column;

    // Determine font number based on SS2/SS3 or active character set
    let fontNumber = 0;
    let mappedCodepoint = codepoint;
    const shift = this._characterSetManager.isSS2Active ? 2
      : this._characterSetManager.isSS3Active ? 3 : 0;
    const paged = this._pendingPage > 0;
    const stored = this.storedBytes(codepoint, shift);

    if (this._pendingPage > 0) {
      // after ESC A to ESC L: the stored byte, in font PAGE_FONT_FIRST + page - 1 (FontTDV2200)
      mappedCodepoint = ((codepoint - 0x20) + this._pendingPageAdd) & 0xFF;
      fontNumber = PAGE_FONT_FIRST + this._pendingPage - 1;
      this._pendingPage = 0;
    } else if (this._characterSetManager.isSS2Active) {
      const result = this._characterSetManager.processSingleShift2(codepoint);
      if (result) {
        fontNumber = result.fontNumber;
        mappedCodepoint = result.mappedChar;
      }
    } else if (this._characterSetManager.isSS3Active) {
      const result = this._characterSetManager.processSingleShift3(codepoint);
      if (result) {
        fontNumber = result.fontNumber;
        mappedCodepoint = result.mappedChar;
      }
    } else {
      // Check active character set for font number
      const activeType = this.getActiveCharacterSetType();
      if (activeType !== TDVCharacterSetType.USASCII) {
        fontNumber = CHARSET_TYPE_TO_FONTNUM[activeType] ?? 0;
      }
    }

    // ISO 646 variant: store variant-specific fontNumber per-cell
    // so Norwegian/Swedish/German chars render with correct bitmap glyphs
    if (fontNumber === 0) {
      const variant = this._iso646Handler.currentISO646Variant;
      if (variant === TDV2200ISO646Variant.Norwegian) {
        fontNumber = 5;
      } else if (variant === TDV2200ISO646Variant.Swedish) {
        fontNumber = 6;
      } else if (variant === TDV2200ISO646Variant.German) {
        fontNumber = 7;
      }
    }

    // VT100 compatibility: DEC Special Graphics (line drawing) via ESC(0
    if (fontNumber === 0 && mappedCodepoint === codepoint) {
      const charSet = this.characterSets[this.activeCharacterSet];
      if (charSet === 2) {
        mappedCodepoint = this.applyCharacterSetMapping(codepoint, 2);
      }
    }

    this.resolveWrap();

    // Insert mode: shift existing characters right
    if (this.insertMode && this.cursor.column < this.width - 1) {
      this.shiftCharactersRight(this.cursor.row, this.cursor.column, 1);
    }

    // Write to buffer
    const cell = this.buffer.getCellRef(this.cursor.row, this.cursor.column);
    cell.codepoint = mappedCodepoint;
    // write_attrs: in Underline the characters between SO and SI take the UR rendition and the
    // others none; a wide line shows none (2215 7.8.5)
    const lineSize = cell.attributes & LINE_SIZE_ATTRIBUTES;
    const shown = this._grm === 1
      ? (this._soActive && lineSize === 0 ? UR_RENDITION[this._ur] : CharacterAttributes.None)
      : this.currentAttributes;
    cell.attributes = shown | lineSize;
    cell.fieldAttribute = 0; // a character written over a mark ends the mark
    cell.foreground = this.currentForeground;
    cell.background = this.currentBackground;
    cell.fontNumber = fontNumber;
    cell.characterSet = this.characterSets[this.activeCharacterSet];
    cell.tdvNationalByte = paged ? -1 : this.nationalStoredByte(codepoint, shift, fontNumber);
    cell.tdvStored = stored;

    // The margin bell, after every character written (U32 94C8 -> 9542): the 72nd position of a
    // single-width line, while the Margin Bell switch is on. Measured on the 9 S firmware on
    // 23 December 2026; as margin_bell in c/src/tdv2200.c. Double width not built (B85).
    if (this.marginBell && this.cursor.column === 71 && !cell.doubleWidth) this.onBell.fire();

    // Advance cursor
    if (this.cursor.column < this.width - 1) {
      this.cursor.column = this.cursor.column + 1;
    } else if (this.autoWrapMode) {
      this.cursor.wrapPending = true;
    }
  }

  /**
   * The terminal's own CLEAR, CTRL and the CLEAR key (F54, keyboard byte FB): nothing goes to the
   * host, lamps 1 to 3 go out with Clear Lamps Both or Key. Measured on the 9 S firmware on
   * 23 December 2026, case 5; rt_term_clear_key in c/src/term.c. The C function also ends a
   * message line and releases a waiting print; this emulator has neither, so there is nothing
   * more to do here.
   */
  clearKey(): void {
    if (this.clearLamps !== 2) this.lampsOneToThreeOut(); // Syn: only the SYN code does it
    this.printClear();
  }

  /**
   * The host bytes, one at a time as rt_parse in c/src/parser.c takes them: while the printer
   * took nothing they wait, and while CSI 5 i is in force they go to the printer.
   */
  override processData(data: Uint8Array): void {
    for (let i = 0; i < data.length; i++) {
      const byte = data[i];
      if (this._printWaiting) {
        this._waiting.push(byte);
      } else if (this._relayOn) {
        this.relayByte(byte);
      } else if (this._grm === 0 && byte >= 0x80) {
        // State A: bit 7 is dropped (U93 2320) and 20h-7Eh in ground go through the SO mapping
        // 25F2 to a mark (measured, A-high-*: A0h stores 12/0F, C1h 11/0F); the parser.c rule
        const low = byte & 0x7F;
        if (this.parser.state === ParserState.Ground && low >= 0x20 && low <= 0x7E) this.writeMark(low);
        else this.parser.processOneByte(low);
      } else if (byte === 0x1B && this._grm === 0 && this._soActive) {
        // 2215 4.2.3: ESC between SO and SI is ignored
      } else {
        this.parser.processOneByte(byte);
      }
    }
    if (this._grm === 0) this.refreshFields();
    this.onInvalidated.fire();
  }

  // --- The printer (c/src/tdv2200.c) ---

  /**
   * The CLEAR key while the printer took nothing: the terminal gives up on it (U32 83E0 clears
   * 5818, which ends the wait at 99C6) and reads the host's bytes again (rt_tdv_print_clear).
   */
  private printClear(): void {
    if (!this._printWaiting) return;
    this._printWaiting = false;
    const bytes = Uint8Array.from(this._waiting);
    this._waiting = [];
    this.processData(bytes);
  }

  /** One piece to the printer; false when it took nothing, and the terminal then waits for CLEAR. */
  private printBytes(data: Uint8Array): boolean {
    if (this.printer !== null && this.printer(data)) return true;
    this._printWaiting = true; // U32 99C6: the firmware retries until the printer takes it
    return false;
  }

  /**
   * The byte the printer gets for a character stored on page 1, U32 99E6: 76h is a backslash with
   * national column 0Bh (Icelandic) and a blank with any other; 40h and up is a blank; below 40h
   * the printer table at 9A16 by character and national column (printer_byte).
   */
  private printerByte(stored: number): number {
    const column = this.nationalColumn();
    if (stored === 0x76) return column === 0x0B ? 0x5C : 0x20;
    if (stored >= 0x40) return 0x20;
    return PRINTER_TABLE[stored][column];
  }

  /**
   * One cell as print screen sees it, U32 994F-997F: the byte to send, or -1 for a blank. Pages 2
   * and 3 are blanks; page 1 goes through printerByte; page 0 sends the stored character, except
   * below 21h or from 80h up (printed_byte). A cell with no stored bytes is a cleared one, stored
   * 00, so a blank. An attribute mark of Graphic Rendition Attr. is a blank too: printed_byte
   * names it by its attribute byte 0Fh, and since its character byte is 10h-1Fh (or 00 for 30h-3Fh)
   * with the top two bits 0, the rule for page 0 already gives a blank here (writeMark).
   */
  private printedByte(cell: TerminalCell): number {
    const stored = cell.tdvStored;
    if (stored < 0) return -1;
    const page = stored >>> 8;
    const byte = stored & 0xFF;
    if (page >= 2) return -1;
    if (page === 1) return this.printerByte(byte);
    if (byte < 0x21 || byte >= 0x80) return -1;
    return byte;
  }

  /**
   * One row as print screen sends it, U32 994F-999A: the cells by printedByte, blanks held back
   * and sent only before the next printed character, then CR LF. False when the printer took
   * nothing (print_row).
   */
  private printRow(row: number): boolean {
    const line: number[] = [];
    let blanks = 0;
    for (let col = 0; col < this.width; col++) {
      const byte = this.printedByte(this.buffer.getCellRef(row, col));
      if (byte < 0) {
        blanks++;
        continue;
      }
      for (; blanks > 0; blanks--) line.push(0x20);
      line.push(byte);
    }
    line.push(0x0D, 0x0A);
    return this.printBytes(Uint8Array.from(line));
  }

  /**
   * Printer Mode Log: the cursor's row goes to the printer before LF, CR with the CRLF set-up, FF
   * and the end-of-line wrap move on (U93 257F, 25A8, 259A -> U32 9587 -> 9918; log_row).
   */
  private logRow(): void {
    if (this.printerMode === 2) this.printRow(this.cursor.row);
  }

  /**
   * CSI i and CSI 0 i: print the screen, U93 3526 -> U32 9923. A form feed when bit 0 of the
   * Printer Form-feed set-up is set, CR, then every row with CR LF after it (994B), and a form
   * feed when bit 1 is set (993E). CSI 5 i starts the relay (3BC6); other numbers are ignored
   * (3526), 4 among them outside a relay. In Log every CSI i is ignored (U93 3BAC, 5F28 = 2).
   * The C library's print_command.
   */
  private printCommand(parser: EscapeSequenceParser): void {
    const what = parser.getParam(0, 0);
    if (this.printerMode === 2) return;
    if (what === 5) {
      // 2215 8.7 MC: "data received from line transfers directly to printer without affecting
      // screen"; processData sends every byte to relayByte from here
      this._relayOn = true;
      this._relayHeld = 0;
      return;
    }
    if (what !== 0) return;
    if ((this.printerFormFeed & 1) !== 0 && !this.printBytes(Uint8Array.of(0x0C))) return;
    if (!this.printBytes(Uint8Array.of(0x0D))) return;
    for (let row = 0; row < this.height; row++) {
      if (!this.printRow(row)) return;
    }
    if ((this.printerFormFeed & 2) !== 0) this.printBytes(Uint8Array.of(0x0C));
  }

  /**
   * One host byte while CSI 5 i is in force. The relay ends on exactly ESC [ 4 i, which is not
   * printed; bytes that began to match and then did not are printed after all (2215 firmware,
   * printer_passthrough_byte 35AE). The C library's rt_tdv_relay_byte.
   */
  private relayByte(byte: number): void {
    if (byte === RELAY_END[this._relayHeld]) {
      this._relayHeld++;
      if (this._relayHeld === RELAY_END.length) {
        this._relayOn = false;
        this._relayHeld = 0;
      }
      return;
    }
    if (this._relayHeld > 0) {
      const held = this._relayHeld;
      this._relayHeld = 0;
      this.printBytes(RELAY_END.subarray(0, held));
    }
    if (byte === RELAY_END[0]) {
      this._relayHeld = 1;
      return;
    }
    this.printBytes(Uint8Array.of(byte));
  }

  private lampsOneToThreeOut(): void {
    for (let lamp = 1; lamp <= 3; lamp++) this.messageLEDs.setState(lamp, TDVMessageLampState.Off);
  }

  /** 2215 4.2.8: on the bottom row the page rolls in Roll, nothing happens in Page (line_feed). */
  protected override handleLineFeed(): void {
    if (this.pageMode && this.cursor.row === this.scrollBottom) {
      this.cursor.wrapPending = false;
      return;
    }
    super.handleLineFeed();
  }

  /**
   * In Page a character in the last column of the bottom row or of the last row does not wrap:
   * the cursor stays there and the next character takes the same place (cursor_right in
   * c/src/tdv2200.c).
   */
  protected override resolveWrap(): void {
    if (this.pageMode && this.cursor.wrapPending
      && (this.cursor.row === this.scrollBottom || this.cursor.row === this.height - 1)) {
      this.cursor.wrapPending = false;
      return;
    }
    // the end-of-line wrap moves on: Printer Mode Log prints the row first (cursor_right, line_feed)
    if (this.cursor.wrapPending && this.autoWrapMode) this.logRow();
    super.resolveWrap();
  }

  // --- TDV2200-specific operation handlers ---

  private handleVideoToggle(parser: EscapeSequenceParser): void {
    // ESC[mode< — Alpha/Graphics toggle
    const mode = parser.getParam(0, 0);
    if (mode === 1) {
      this._hasGraphicsExtension = true;
    } else if (mode === 0) {
      this._hasGraphicsExtension = false;
    }
  }

  private handleModeControl(parser: EscapeSequenceParser): void {
    // ESC[n> — Mode control
    const mode = parser.getParam(0, 0);
    switch (mode) {
      case 0: this._hasGraphicsExtension = false; break;
      case 1: this._hasGraphicsExtension = true; break;
      case 2: this._isTektronixMode = true; break;
      case 3: this._isTektronixMode = false; break;
    }
  }

  private handleInsertLinesInWorkArea(parser: EscapeSequenceParser): void {
    const count = parser.getParam(0, 1);
    const wa = this.workAreas.getCurrentWorkArea();
    if (this.cursor.row < wa.top || this.cursor.row > wa.bottom) return;
    // Insert lines within the work area
    for (let i = 0; i < count; i++) {
      this.buffer.scrollDownRegion(this.cursor.row, wa.bottom);
    }
  }

  private handleDeleteLinesInWorkArea(parser: EscapeSequenceParser): void {
    const count = parser.getParam(0, 1);
    const wa = this.workAreas.getCurrentWorkArea();
    if (this.cursor.row < wa.top || this.cursor.row > wa.bottom) return;
    // Delete lines within the work area
    for (let i = 0; i < count; i++) {
      this.buffer.scrollUpRegion(this.cursor.row, wa.bottom);
    }
  }

  private handleInsertCharactersWithExtent(parser: EscapeSequenceParser): void {
    const count = parser.getParam(0, 1);
    this.insertCharacters(this.cursor.row, this.cursor.column, count);
  }

  private handleDeleteCharactersWithExtent(parser: EscapeSequenceParser): void {
    const count = parser.getParam(0, 1);
    this.deleteCharacters(this.cursor.row, this.cursor.column, count);
  }

  // --- Query/Response ---

  protected override handleDeviceAttributesQuery(): string {
    if (this._compatibilityHandler.is2115CompatibilityMode) {
      return '\x1b[?115;0c';
    }
    return '\x1b[?220;0c';
  }

  protected override handleSecondaryDeviceAttributesQuery(): string {
    return '\x1b[>220;0;0c';
  }

  protected override handleTerminalIdentification(): string {
    if (this._compatibilityHandler.is2115CompatibilityMode) {
      return '\x1b[?115;0c';
    }
    return '\x1b[?220;0c';
  }

  protected override handle2115CompatibilityMode(enable: boolean): void {
    this._compatibilityHandler.set2115CompatibilityMode(enable);
  }

  protected override get2115CompatibilityMode(): boolean {
    return this._compatibilityHandler.is2115CompatibilityMode;
  }

  // --- Double Width/Height ---

  protected override handleDoubleWidthHeight(finalByte: number): void {
    super.handleDoubleWidthHeight(finalByte);
  }

  // --- Terminal Type ---

  override getTerminalType(): string {
    let type = 'TDV2200';
    if (this._hasGraphicsExtension) type += ' [GRAPHICS]';
    if (this._isTektronixMode) type += ' [TEKTRONIX]';
    const variant = this._iso646Handler.currentISO646Variant;
    if (variant !== TDV2200ISO646Variant.International) {
      const names = ['', 'Norwegian', 'Swedish', 'German'];
      type += ` [ISO646:${names[variant]}]`;
    }
    return type;
  }

  override getTerminalCapabilities(): string {
    return 'TDV2200: Character sets, ISO 646 variants, Protected areas, Work areas, LEDs, Push keys, Rectangle operations, Double width/height, Graphics extension';
  }

  // --- Character Set Variants ---

  override getAvailableCharacterSetVariants(): { value: number; description: string }[] {
    return [
      { value: TDV2200ISO646Variant.International, description: 'International (US ASCII)' },
      { value: TDV2200ISO646Variant.Norwegian, description: 'Norwegian/Danish' },
      { value: TDV2200ISO646Variant.Swedish, description: 'Swedish/Finnish' },
      { value: TDV2200ISO646Variant.German, description: 'German' },
    ];
  }

  override getISO646LanguageCode(): string | null {
    switch (this._iso646Handler.currentISO646Variant) {
      case TDV2200ISO646Variant.Norwegian: return 'no';
      case TDV2200ISO646Variant.Swedish: return 'sv';
      case TDV2200ISO646Variant.German: return 'de';
      default: return null;
    }
  }

  /** Get the ISO 646 handler (for testing) */
  get iso646Handler(): TDVISO646VariantHandler { return this._iso646Handler; }

  /** Get the compatibility handler (for testing) */
  get compatibilityHandler(): TDV2115CompatibilityHandler { return this._compatibilityHandler; }

  /** Get the character set manager (for testing) */
  get characterSetManager(): TDVCharacterSetManager { return this._characterSetManager; }

  /** Get the DCS handler (for testing) */
  get dcsHandler(): TDVDCSHandler { return this._dcsHandler; }
}

/**
 * The rendition of an attribute mark by the top three bits of its byte less 2 (2215 figure 4.1):
 * low intensity, blink, inverse, underline, invisible, normal (k_rendition in c/src/tdv2200.c).
 */
const MARK_RENDITION: readonly number[] = [
  CharacterAttributes.Dim, CharacterAttributes.Blink, CharacterAttributes.Reverse,
  CharacterAttributes.Underline, CharacterAttributes.Hidden, CharacterAttributes.None,
];

/** The code a mark is stored with, ORed with 10h (U93 25F2); -1 for 30h-3Fh, not read (k_code). */
const MARK_CODE: readonly number[] = [0x02, -1, 0x01, 0x04, 0x0F, 0x00];

/** The 14 renditions of the UR switch, 2215 8.7.1 note 3 (k_ur in c/src/tdv_modes.c). */
const UND = CharacterAttributes.Underline;
const INV = CharacterAttributes.Reverse;
const LOW = CharacterAttributes.Dim;
const BLNK = CharacterAttributes.Blink;
const UR_RENDITION: readonly number[] = [
  UND, 0, INV, LOW, INV | LOW, INV | UND, UND | LOW, INV | LOW | UND,
  BLNK, INV | BLNK, LOW | BLNK, INV | LOW | BLNK, UND | BLNK, INV | UND | BLNK,
];
