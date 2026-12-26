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
import { CursorStyle } from '../CursorState';
import { ParserState } from '../../parser/ParserState';
import { PAGE_FONT_FIRST } from '../../fonts/FontTDV2200';
import { NATIONAL_POSITIONS, NATIONAL_STORE, PRINTER_TABLE } from './TDV2200NationalStore';

/** ESC [ 4 i, the end of the printer relay (9 S firmware findings, CSI p i). */
const RELAY_END = Uint8Array.of(0x1B, 0x5B, 0x34, 0x69);

/** The privacy message (ESC ^): none, its text being read, or shown until the CLEAR key. */
const enum MessageState { None, Reading, Shown }

/**
 * Whether the byte after ESC and one byte of 20h to 2Fh belongs to the sequence. Measured (B-esc-20
 * to B-esc-2F): it does not, the sequence is two bytes and the byte is shown, except ESC #. ESC ( n
 * to ESC + n and ESC % I N S G are kept as in the C library (rt_tdv_escape_takes).
 */
function escapeTakes(lead: number, byte: number): boolean {
  if (lead === 0x23) return true;
  if (lead >= 0x28 && lead <= 0x2B) return (byte >= 0x30 && byte <= 0x39) || byte === 0x42;
  return lead === 0x25 && 'INSG'.includes(String.fromCharCode(byte));
}

export class TDV2200Emulator extends TDVEmulatorBase {
  /** The page of the next character after ESC A to ESC L: 1 to 3, 0 none. */
  private _pendingPage = 0;

  /**
   * The printer: print screen (CSI i), the relay (CSI 5 i) and Printer Mode Log hand it bytes.
   * True when it took them. Null, or false, is a printer that takes nothing: the terminal then
   * reads no host bytes until the CLEAR key, as the real one waits on its printer (U32 99C6).
   * The C library's print callback (src/c/shared/terminal/include/retroterm/rt_term.h,
   * RtCallbacks).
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
   * U93 34F0); the C library's national_choice in src/c/shared/terminal/term_internal.h.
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
   * C library's sw.page_mode in src/c/shared/terminal/tdv_modes.c and line_feed and cursor_right in
   * src/c/shared/terminal/tdv2200.c.
   */
  pageMode: boolean = false;

  /**
   * The Clear Lamps set-up (5F20): 0 Both, 1 Key, 2 Syn. CSI 61 h steps it up and stays at Syn,
   * CSI 61 l sets Both (step() and mode 61 in src/c/shared/terminal/tdv_modes.c). SYN puts lamps 1
   * to 3 out with Both or Syn, the CLEAR key (clearKey) with Both or Key; lamp 4 is never put out.
   * Measured on the TDV 2200/9 S firmware on 23 December 2026 (case 5 of
   * measured-open-cases-2026-12-23.txt in the C# RetroTerm repository; it boots at Both, 5F20 =
   * 00). A set-up switch, so a reset keeps it, as crIsCrlf.
   */
  clearLamps: number = 0;

  /**
   * Graphic Rendition Mode: 0 Attribute, 1 Underline, 2 SGR; CSI 62 h steps it up, CSI 62 l sets
   * 0, as the C library's tdv_modes.c. It starts at 2: every TDV 2200 emulator starts in set-up
   * state B (src/shared/spec/tdv2200/README.md).
   */
  private _grm = 2;

  /**
   * SO came and SI has not yet, with Graphic Rendition Attr. or Underline (shift_code in
   * src/c/shared/terminal/tdv2200.c, 2215 4.2.3). In Attr. each byte 20h-7Eh is then an attribute
   * mark; in Underline the characters take the UR rendition. In SGR, SO does nothing (measured,
   * B-so-si).
   */
  private _soActive = false;

  /**
   * The Underline Representation set-up (5F2C, mode 56): 0 to 13, the 14 renditions of 2215 8.7.1
   * note 3; CSI 56 h steps it up and stays at 13, CSI 56 l sets 0 (tdv.ur in
   * src/c/shared/terminal/tdv_modes.c).
   */
  private _ur = 0;

  /**
   * Vertical Editing Mode (mode 7): false FOLLOWING, true PRECEDING. IL and DL then move the lines
   * above the cursor in place of those below (2215 8.7.1 VEM; the ROM's CSI n L and M at U93 3901).
   */
  protected editingPreceding = false;

  /** Beginning of Line Wrap (mode 31): BS in column 1 goes to the end of the row above (2215 4.2.6). */
  private _beginWrap = false;

  /** SGR 50: a written character keeps the rendition of the place it is written in (tdv.neutral). */
  private _neutral = false;

  /** Bytes DLE (Cursor Load) still waits for, 2 to 0, and the line it has (dle_left, dle_line). */
  private _dleLeft = 0;
  private _dleLine = 0;

  /** ESC came while Extended Control is off: only ESC Q counts (escape_2115 in
   * src/c/shared/terminal/parser.c). */
  private _escape2115 = false;

  /** ESC A to ESC L: the next byte is a character even when it is a control code (next_is_char). */
  private _nextIsChar = false;

  /**
   * The privacy message ESC ^ text ESC \ (2215 7.9.2, src/c/shared/terminal/tdv_message.c).
   * Reading: its text goes to the last row. Shown: host bytes wait in _waiting until the CLEAR key
   * puts the row back.
   */
  private _message: MessageState = MessageState.None;
  private _messageEscape = false;
  private _messageLength = 0;
  private _messageUnder: TerminalCell[] = [];
  private _messageCursor = { row: 0, col: 0 };

  /**
   * "Who are you" (CSI c, ESC Z): the TDV 2200/9 S gives no answer (measured, B-esc-Z and B-csi-c).
   * True makes it answer as a VT100, ESC [ ? 1 ; 2 c, for programs that must find a terminal; the
   * C library's switch answers_who, also off by default.
   */
  answersWho = false;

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

    // A control code inside ESC [ is not carried out and ends the sequence; what follows is ordinary
    // input (2215 7.9.3; CR and LF measured on the 9 S firmware, log (d)). As csi_control in
    // src/c/shared/terminal/parser.c.
    this.parser.csiEndingControls = new Array<boolean>(32).fill(true);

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
  /** Lamps 1 to 3 as on or off; the lamps themselves are messageLEDs. */
  get leds(): boolean[] {
    return [1, 2, 3].map((lamp) => this.messageLEDs.getState(lamp) !== TDVMessageLampState.Off);
  }

  /**
   * True for the ND-1200 type (ND1200Emulator), which has the rectangle and work area commands and
   * the cursor commands that the TDV 2200/9 S drops (RT_MODEL_ND1200 of the C library).
   */
  protected get isNd1200(): boolean { return false; }

  /** The TDV 2200/9 S has a tab stop in every column (measured, B-tab-plain, B-tab-at-col-20). */
  protected override get defaultTabInterval(): number { return 1; }

  /** Extended Control: on, ESC and CSI sequences work; off, only ESC Q does (2215 3.1). */
  get extendedControl(): boolean { return !this._compatibilityHandler.is2115CompatibilityMode; }

  /**
   * Extended Control on or off (mode 66, ESC Q). Off leaves Graphic Rendition SGR for Attr., and
   * that change erases the screen; where the cursor goes is not measured, so it stays
   * (rt_tdv_set_extended in src/c/shared/terminal/tdv2200.c).
   */
  setExtendedControl(on: boolean): void {
    this._compatibilityHandler.set2115CompatibilityMode(!on);
    if (!on && this._grm === 2) this.setGraphicRenditionMode(0);
  }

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
    this._ur = 0; // the C library's reset clears tdv, ur with it (src/c/shared/terminal/term.c)
    this.editingPreceding = false;
    this._beginWrap = false;
    this._neutral = false;
    this._dleLeft = 0;
    this._escape2115 = false;
    this._nextIsChar = false;
    this._pendingPage = 0;
    this._message = MessageState.None;
    // End of Line Wrap (mode 36) is off: a character in the last column leaves the cursor there and
    // the next one takes its place (measured, B-col79-two and B-row24-col79)
    this.autoWrapMode = false;
    this.cursor.autoWrap = false;
    if (this._characterSetManager) this._characterSetManager.reset();
    if (this._compatibilityHandler) this._compatibilityHandler.reset();
    if (this._dcsHandler) this._dcsHandler.reset();
    if (this.messageLEDs) this.messageLEDs.clear();
    this._hasGraphicsExtension = false;
    this._isTektronixMode = false;
  }

  // --- Control Character Handling ---

  /**
   * The control codes of 2215 8.4, the same with Extended Control on and off (measured,
   * host-sequences.json c0, dle, roll, line-end); a code that is not in the table is ignored.
   * execute_movement and rt_tdv_execute in src/c/shared/terminal/tdv2200.c.
   */
  protected override handleExecute(control: number): void {
    switch (control) {
      case 0x02: // STX: the video off, the whole picture blank; screen memory and cursor kept
      case 0x03: // ETX: the video on. Measured on the 9 S firmware, 23 December 2026, case 3
        this._compatibilityHandler.setVideoOn(control === 0x03);
        return;
      case 0x04: // EOT: erases the row, the cursor to its start; a wide row stays wide (2215 7.8.4)
        this.blankCells(this.cursor.row, 0, this.width - 1);
        this.place(this.cursor.row, 0);
        return;
      case 0x05: // ENQ, ACK and NAK: lamps 1, 2 and 3 on
        this.messageLEDs.setState(1, TDVMessageLampState.Lit);
        return;
      case 0x06:
        this.messageLEDs.setState(2, TDVMessageLampState.Lit);
        return;
      case 0x15:
        this.messageLEDs.setState(3, TDVMessageLampState.Lit);
        return;
      case 0x16: // SYN: lamps 1 to 3 out with Clear Lamps Both or Syn, lamp 4 kept, case 5
        if (this.clearLamps !== 1) this.lampsOneToThreeOut(); // Key: only the CLEAR key does it
        return;
      case 0x07: // BEL: 2508 sounds the bell only with the Bell set-up On (5F16 = 0, 1061)
        if (!this.bellOff) this.onBell.fire();
        return;
      case 0x08:
        this.cursorLeft();
        return;
      case 0x09: // HT: nothing with Extended Control off (measured, A-tab-plain)
        if (this.extendedControl) this.handleTab();
        return;
      case 0x0A:
        this.handleLineFeed();
        return;
      case 0x0B: // VT: down, and on the last row nothing
        this.place(this.cursor.row + 1, this.cursor.column);
        return;
      case 0x0C: // FF rolls the page up and leaves the cursor; Log prints the row first (U93 259A)
        this.logRow();
        this.scrollUp();
        return;
      case 0x17: // ETB rolls the page down and leaves the cursor
        this.scrollDown();
        return;
      case 0x0D: // CR, and with the CRLF set-up a line feed after it (log (b))
        this.place(this.cursor.row, 0);
        if (this.crIsCrlf) this.handleLineFeed();
        return;
      case 0x0E: // SO and SI: marks or underline in Attr. and Underline (shift_code, 2215 4.2.3)
        if (this._grm !== 2) this._soActive = true; // in SGR it does nothing (measured, B-so-si)
        return;
      case 0x0F:
        if (this._grm !== 2) this._soActive = false;
        else this._invokedCharacterSet = 0; // ND-1200: SI ends ESC n and ESC o (5.68)
        return;
      case 0x10: // DLE, Cursor Load: two binary bytes follow (dleByte)
        this._dleLeft = 2;
        return;
      case 0x18:
        this.cursorRight();
        return;
      case 0x19:
        this.erasePage();
        this.cursorHome();
        return;
      case 0x1C:
        this.place(this.cursor.row - 1, this.cursor.column);
        return;
      case 0x1D:
        this.cursorHome();
        return;
      // 1Fh, US, gives the bytes after it to the graphics board; this emulator has no board, and
      // without it US is ignored (U93 26FA)
    }
  }

  // --- The cursor and the rows ---

  /** The last column of a row: a double-width row has 39 positions (2215 7.8; rt_last_col). */
  protected lastColumn(row: number): number {
    return this.buffer.getCellRef(row, 0).doubleWidth ? 38 : this.width - 1;
  }

  /** The cursor to a place, held inside the screen and inside a double-width row (rt_move_to). */
  protected place(row: number, col: number): void {
    const r = Math.max(0, Math.min(this.height - 1, row));
    this.cursor.moveTo(r, Math.min(col, this.lastColumn(r)));
  }

  /** Cursor right, also after a written character (2215 4.2.7, 4.2.8; cursor_right). */
  private cursorRight(): void {
    const { row, column } = this.cursor;
    if (column < this.lastColumn(row)) {
      this.place(row, column + 1);
      return;
    }
    const atEnd = row === this.scrollBottom || row === this.height - 1;
    if (!this.autoWrapMode || (this.pageMode && atEnd)) return;
    this.handleLineFeed();
    this.place(this.cursor.row, 0);
  }

  /** Cursor left (2215 4.2.6; cursor_left). */
  private cursorLeft(): void {
    const { row, column } = this.cursor;
    if (column > 0) this.place(row, column - 1);
    else if (this._beginWrap && row > 0) this.place(row - 1, this.width - 1);
  }

  /** One byte after DLE: line 0 to 24, column 0 to 79, else ignored (2215 8.4, 7.9.1; measured). */
  private dleByte(byte: number): void {
    this._dleLeft--;
    if (this._dleLeft === 1) this._dleLine = byte;
    else if (this._dleLine < this.height && byte < this.width) this.place(this._dleLine, byte);
  }

  /** Blanks cells of a row; a double-width row stays one (2215 7.8.4, EL and EOT; rt_blank). */
  protected blankCells(row: number, from: number, to: number): void {
    for (let col = from; col <= to; col++) {
      const cell = this.buffer.getCellRef(row, col);
      const wide = cell.doubleWidth;
      cell.copyFrom(TerminalCell.space());
      if (wide) this.widen(cell, true);
    }
  }

  private widen(cell: TerminalCell, wide: boolean): void {
    cell.doubleWidth = wide;
    cell.doubleHeight = false;
    cell.attributes &= ~LINE_SIZE_ATTRIBUTES;
    if (wide) cell.attributes |= CharacterAttributes.DoubleWidth;
  }

  private setRowWide(row: number, wide: boolean): void {
    for (let col = 0; col < this.width; col++) this.widen(this.buffer.getCellRef(row, col), wide);
  }

  /** Blank cells come in at col and the cells up to end move right (rt_insert_cells). */
  protected insertCells(row: number, col: number, count: number, end: number): void {
    const n = Math.min(count, end - col + 1);
    for (let c = end; c >= col + n; c--) {
      this.buffer.getCellRef(row, c).copyFrom(this.buffer.getCellRef(row, c - n));
    }
    this.blankCells(row, col, col + n - 1);
  }

  /** Cells go away at col and the cells up to end move left (rt_delete_cells). */
  protected deleteCells(row: number, col: number, count: number, end: number): void {
    const n = Math.min(count, end - col + 1);
    for (let c = col; c <= end - n; c++) {
      this.buffer.getCellRef(row, c).copyFrom(this.buffer.getCellRef(row, c + n));
    }
    this.blankCells(row, end - n + 1, end);
  }

  // --- ESC Sequence Handling ---

  protected override handleEscapeSequence(parser: EscapeSequenceParser): void {
    const finalByte = parser.finalByte;
    const intermediates = parser.getIntermediates();

    if (intermediates.length === 0) {
      switch (finalByte) {
        case 0x51: // ESC Q: only counts with Extended Control off (escape2115)
          return;
        case 0x5A: // ESC Z
          this.whoAreYou();
          return;
        case 0x4E: // ESC N — SS2 (Single Shift to G2)
          this._characterSetManager.activateSS2();
          return;
        case 0x4F: // ESC O — SS3 (Single Shift to G3)
          this._characterSetManager.activateSS3();
          return;
        case 0x6E: // ESC n and ESC o: LS2 and LS3 of the ND-1200 (ND-12054-1 5.34). On the
        case 0x6F: // TDV 2200/9 S two bytes that do nothing (measured, B-esc-6E and B-esc-6F)
          if (this.isNd1200) this._invokedCharacterSet = finalByte === 0x6E ? 2 : 3;
          return;
      }
      // ESC A to ESC L. With Extended Control on, the next character is drawn as ROM picture
      // page x 100h + its stored byte: page 1 for A-D, 2 for E-H, 3 for I-L, byte
      // (c - 20h) + 40h x (letter mod 4) (src/shared/spec/tdv2200/host-sequences.json B-esc-41 to
      // B-esc-4C; TDV 2200/9 S User's Guide figure 10.1; the C library's
      // src/c/shared/terminal/tdv2200.c, select_page).
      if (finalByte >= 0x41 && finalByte <= 0x4C) {
        const index = finalByte - 0x41;
        this._pendingPage = Math.floor(index / 4) + 1;
        this._pendingPageAdd = (index % 4) * 0x40;
        this._nextIsChar = true;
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

    // ESC # 6 and ESC # 5: a row double-width or single-width again. Only in Graphic Rendition SGR
    // (2215 7.8.5); what is right of position 39 is lost, and a wide row shows no rendition (7.8).
    // ESC # with any other byte does nothing (measured, B-esc-23-30 to B-esc-23-39).
    if (intermediates.length === 1 && intermediates[0] === 0x23) {
      const row = this.cursor.row;
      if (finalByte === 0x36 && this._grm === 2) {
        this.blankCells(row, 39, this.width - 1);
        for (let col = 0; col < 39; col++) {
          this.buffer.getCellRef(row, col).attributes = CharacterAttributes.None;
        }
        this.setRowWide(row, true);
        this.place(row, this.cursor.column);
      } else if (finalByte === 0x35) {
        this.setRowWide(row, false);
      }
      return;
    }

    super.handleEscapeSequence(parser);
  }

  /** CSI c and ESC Z; see answersWho (who_are_you). */
  private whoAreYou(): void {
    if (this.answersWho) this.reply('\x1b[?1;2c');
  }

  protected reply(text: string): void {
    this.onResponseReady.fire(text);
    this.sendResponse(Uint8Array.from(text, (c) => c.charCodeAt(0)));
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

  /** SM / RM, 2215 8.7.1, by the C library's rt_tdv_mode in src/c/shared/terminal/tdv_modes.c. */
  protected override handleStandardMode(parser: EscapeSequenceParser, enable: boolean): void {
    for (let i = 0; i < parser.paramCount; i++) this.setMode(parser.getRawParam(i), enable);
  }

  private setMode(mode: number, enable: boolean): void {
    /** A switch with several choices: SM steps one up and stays at the last, RM sets the first. */
    const step = (value: number, last: number): number => (enable ? Math.min(value + 1, last) : 0);
    switch (mode) {
      case 4: this.insertMode = enable; break; // ND-1200 5.64
      case 7: this.editingPreceding = enable; break; // VEM: FOLLOWING, PRECEDING
      case 31: this._beginWrap = enable; break; // BOL: STOP, WRAP
      case 32: this.crIsCrlf = enable; break; // CR, CRLF (log (c))
      case 36: this.setEndOfLineWrap(enable); break; // EOL: STOP, WRAP
      case 47: this.pageMode = enable; break;
      case 54: this.marginBell = !enable; break; // 2215 8.7.1: RM on, SM off
      case 56: this._ur = step(this._ur, 13); break;
      case 60: this.smoothScrollMode = enable; break;
      case 61: this.clearLamps = step(this.clearLamps, 2); break;
      case 62: {
        // A change of Graphic Rendition Mode erases the screen and puts the cursor home: CSI 62 l
        // in state B, measured on the 9 S firmware on 23 December 2026 (case 4 of
        // measured-open-cases-2026-12-23.txt in the C# RetroTerm repository)
        const was = this._grm;
        this.setGraphicRenditionMode(step(this._grm, 2));
        if (this._grm !== was) this.cursorHome();
        break;
      }
      case 66: this.setExtendedControl(enable); break;
      case 68: this.cursor.style = enable ? CursorStyle.Block : CursorStyle.BlinkingUnderline; break;
      case 69: this.printerMode = step(this.printerMode, 2); break;
      case 72: this.printerFormFeed = step(this.printerFormFeed, 3); break;
      case 80: this.applicationKeypad = enable; break;
    }
  }

  private setEndOfLineWrap(on: boolean): void {
    this.autoWrapMode = on;
    this.cursor.autoWrap = on;
  }

  /** A change of Graphic Rendition Mode erases the screen (2215 4.2.3; rt_tdv_set_grm). */
  private setGraphicRenditionMode(grm: number): void {
    if (this._grm === grm) return;
    this._grm = grm;
    this._soActive = false;
    this._neutral = false;
    this.currentAttributes = CharacterAttributes.None;
    this.erasePage();
  }

  /**
   * CSI n X runs on over the row ends and stops after the last row when the count is larger than
   * what is left: no wrap to row 1, not refused, the cursor stays. Measured on the TDV 2200/9 S
   * firmware, 22 December 2026 (CSI 25;70 H CSI 20 X and CSI 24;70 H CSI 100 X, log Q3); the C
   * library's edit_chars in src/c/shared/terminal/tdv_edit.c.
   */
  protected override eraseCharacters(row: number, col: number, count: number): void {
    const here = row * this.width + col;
    this.eraseSpan(here, Math.min(here + count, this.width * this.height) - 1);
  }

  /** True when the cell is an attribute mark of Graphic Rendition Attr. (SO Y SI). */
  isAttributeMark(row: number, col: number): boolean {
    return this.buffer.getCellRef(row, col).fieldAttribute !== 0;
  }

  /**
   * CSI m, 2215 8.7 and 7.9.3; rt_tdv_sgr in src/c/shared/terminal/tdv_modes.c. Only in Graphic
   * Rendition SGR. Each command sets the whole rendition: 2 low intensity, 4 underline, 5 blink, 7
   * inverse, 8 invisible, 0 and an empty one normal; there is no bold, italic, strike or colour.
   * With 8 the others do not count (measured, B-sgr-pair-7-8). Only numbers it does not know:
   * nothing changes. 50 keeps the rendition of the place a character is written in.
   */
  protected override handleSgr(parser: EscapeSequenceParser): void {
    if (this._grm !== 2) return;
    let known = parser.paramCount === 0;
    let bits: number = CharacterAttributes.None;
    for (let i = 0; i < parser.paramCount; i++) {
      const value = parser.getRawParam(i);
      if (value === 50) {
        this._neutral = true;
        return;
      }
      if (value === 0 || SGR_RENDITION[value] !== undefined) known = true;
      bits |= SGR_RENDITION[value] ?? 0;
    }
    if (!known) return;
    if (bits & CharacterAttributes.Hidden) bits = CharacterAttributes.Hidden;
    // 2215 8.7 lists the combinations; low intensity, underline and blink together is not one
    if ((bits & (LOW | UND | BLNK)) === (LOW | UND | BLNK)) return;
    this._neutral = false;
    this.currentAttributes = bits;
  }

  /**
   * ED: 0 from the cursor, 1 up to it, 2 all; another number is ignored (2215 7.9.3). In Attr. only
   * up to the first attribute mark. Rows that lie wholly inside become single-width, also when a
   * mark stopped the erase (2215 7.8.4; erase_display in src/c/shared/terminal/tdv_edit.c).
   */
  protected override handleEraseInDisplay(mode: number): void {
    if (mode > 2) return;
    const { row, column } = this.cursor;
    const here = row * this.width + column;
    this.eraseSpan(mode === 0 ? here : 0, mode === 1 ? here : this.width * this.height - 1);
    const first = mode === 0 ? row + (column > 0 ? 1 : 0) : 0;
    const last = mode === 1 ? row - (column < this.width - 1 ? 1 : 0) : this.height - 1;
    for (let r = first; r <= last; r++) this.setRowWide(r, false);
  }

  /** EL: as ED, inside the cursor's row; a double-width row stays one (2215 7.8.4; erase_line). */
  protected override handleEraseInLine(mode: number): void {
    if (mode > 2) return;
    const start = this.cursor.row * this.width;
    const here = start + this.cursor.column;
    this.eraseSpan(mode === 0 ? here : start, mode === 1 ? here : start + this.width - 1);
  }

  /** Erases from one screen place to another, both included; in Attr. up to the first mark (erase_span). */
  private eraseSpan(from: number, to: number): void {
    for (let at = from; at <= to; at++) {
      const row = Math.floor(at / this.width);
      const col = at % this.width;
      if (this._grm === 0 && this.isAttributeMark(row, col)) return;
      this.blankCells(row, col, col);
    }
  }

  /**
   * The last column ICH and DCH may move in Attr.: the place before the first mark from the cursor
   * on, else the end of the line (shift_end in src/c/shared/terminal/tdv_edit.c). Less than the
   * cursor's column when the cursor is on a mark: then nothing moves.
   */
  private shiftEnd(row: number, col: number): number {
    for (let c = col; this._grm === 0 && c < this.width; c++) {
      if (this.isAttributeMark(row, c)) return c - 1;
    }
    return this.lastColumn(row);
  }

  /** ICH; more than fit from the cursor to column 80 is ignored (2215 7.9.3; edit_chars). */
  protected override insertCharacters(row: number, col: number, count: number): void {
    const end = this.shiftEnd(row, col);
    if (count > this.width - col || end < col) return;
    this.insertCells(row, col, count, end);
  }

  /** DCH, as ICH. */
  protected override deleteCharacters(row: number, col: number, count: number): void {
    const end = this.shiftEnd(row, col);
    if (count > this.width - col || end < col) return;
    this.deleteCells(row, col, count, end);
  }

  /**
   * IL and DL (edit_lines in src/c/shared/terminal/tdv_edit.c). The lines below the cursor move, or
   * with Vertical Editing Mode PRECEDING those above it. In Attr. nothing on a row with a mark, and
   * the lines move only up to the nearest row with one (2215 7.6). The cursor stays in its column
   * (measured, host-sequences.json B-csi-4C and B-csi-4D).
   */
  private editLines(insert: boolean, count: number): void {
    const row = this.cursor.row;
    let first = this.scrollTop;
    let last = this.scrollBottom;
    if (row < first || row > last) return;
    if (this._grm === 0) {
      if (this.rowHasMark(row)) return;
      for (let r = row + 1; r <= last; r++) if (this.rowHasMark(r)) last = r - 1;
      for (let r = row - 1; r >= first; r--) if (this.rowHasMark(r)) first = r + 1;
    }
    if (this.editingPreceding) last = row;
    else first = row;
    const n = Math.min(count, last - first + 1);
    // following and insert, or preceding and delete, move the lines down; the rest move them up
    if (insert !== this.editingPreceding) this.buffer.insertLines(first, n, last);
    else this.buffer.deleteLines(first, n, last);
  }

  private rowHasMark(row: number): boolean {
    for (let c = 0; c < this.width; c++) {
      if (this.isAttributeMark(row, c)) return true;
    }
    return false;
  }

  /**
   * An attribute mark at the cursor (rt_tdv_attribute and attribute_bytes in
   * src/c/shared/terminal/tdv2200.c): a blank cell, the rendition by the top three bits of y (2215
   * figure 4.1: 20h-2Fh low intensity, 30h-3Fh blink, 40h-4Fh inverse, 50h-5Fh underline, 60h-6Fh
   * invisible, 70h-7Eh normal), stored 10h + code (U93 25F2: 2, -, 1, 4, 0Fh, 0) with attribute
   * byte 0Fh. 30h-3Fh go to 2658, which is not read: those keep the stored bytes 0. This emulator
   * keeps only the top two bits of the attribute byte (tdvStored), so the mark itself
   * (fieldAttribute, 1 + the row of figure 4.1) stands for its low six bits 0Fh. The margin bell is
   * checked and the cursor moves on, as for a character.
   */
  private writeMark(y: number): void {
    const index = ((y >>> 4) & 0x07) - 2;
    const code = MARK_CODE[index];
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
    this.cursorRight();
  }

  /**
   * Attr.: every cell takes the rendition of the last mark before it, over the row ends; the
   * cells before the first mark are normal (rt_tdv_refresh_fields in
   * src/c/shared/terminal/tdv_edit.c). The C library runs it after a piece of host data that
   * changed a cell; every change of a cell there marks the fields to be worked out again, so this
   * is run after every piece in Attr.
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

  /**
   * CSI sequences. The 9 S acts on the finals @ A-D H J-M P R-U X Z g h i l m n and drops every
   * other one (its table at U93 3EDB); a byte 20h-2Fh makes the sequence bad and it is dropped
   * (284B-28BF), and so do a number over 255 and more than 15 numbers (2215 7.9.3). rt_tdv_csi and
   * plain_sequence in src/c/shared/terminal/tdv2200.c. The ND-1200 type has more, nd1200Sequence.
   */
  protected override handleCsiSequence(parser: EscapeSequenceParser): void {
    if (parser.privateMarker !== 0) {
      this.markedSequence(parser);
      return;
    }
    if (parser.paramCount > 15 || parser.getParams().some((value) => value > 255)) return;
    if (this.isNd1200 && this.nd1200Sequence(parser)) return;
    if (parser.getIntermediates().length > 0) return;

    const row = this.cursor.row;
    const col = this.cursor.column;
    switch (parser.finalByte) {
      case 0x41: case 0x42: case 0x43: case 0x44: case 0x48:
        this.moveCursor(parser);
        break;
      case 0x4A: this.handleEraseInDisplay(parser.getParam(0, 0)); break;
      case 0x4B: this.handleEraseInLine(parser.getParam(0, 0)); break;
      case 0x4C: this.editLines(true, parser.getParam(0, 1)); break;
      case 0x4D: this.editLines(false, parser.getParam(0, 1)); break;
      case 0x40: this.insertCharacters(row, col, parser.getParam(0, 1)); break;
      case 0x50: this.deleteCharacters(row, col, parser.getParam(0, 1)); break;
      case 0x58: this.eraseCharacters(row, col, parser.getParam(0, 1)); break;
      case 0x5A: this.backTab(); break;
      case 0x67: this.handleTabClear(parser.getParam(0, 0)); break;
      case 0x68: this.handleStandardMode(parser, true); break;
      case 0x6C: this.handleStandardMode(parser, false); break;
      case 0x6D: this.handleSgr(parser); break;
      case 0x6E: // two digits each, ESC [ 0 4 ; 0 8 R (measured, B-csi-6n-r3c7; U93 3A77)
        if (parser.getParam(0, 0) === 6) this.reply(this.handleCursorPositionReport());
        break;
      case 0x63:
        if (parser.getParam(0, 0) === 0) this.whoAreYou();
        break;
      case 0x55: this.handleNationalCommand(parser); break;
      case 0x69: this.printCommand(parser); break;
      case 0x52: this.handleLamps(parser, TDVMessageLampState.Off); break;
      case 0x53: this.handleLamps(parser, TDVMessageLampState.Lit); break;
      case 0x54: this.handleLamps(parser, TDVMessageLampState.Blinking); break;
      // The two below are not in the ROM's table and not in the C library; kept for the programs
      // that switch the graphics extension with them (handleVideoToggle, handleModeControl)
      case 0x3C: this.handleVideoToggle(parser); break;
      case 0x3E: this.handleModeControl(parser); break;
    }
  }

  /** The commands only the ND-1200 type has; true when it took the sequence (ND1200Emulator). */
  protected nd1200Sequence(_parser: EscapeSequenceParser): boolean { return false; }

  /**
   * CSI with ? or >. The 9 S ignores every one with a ? (289F, 28A7); this emulator, as the C
   * library, keeps the DEC private modes and CSI > c for programs that use them (marked_sequence).
   */
  private markedSequence(parser: EscapeSequenceParser): void {
    const enable = parser.finalByte === 0x68;
    const isMode = enable || parser.finalByte === 0x6C;
    if (parser.privateMarker === 0x3F && isMode && parser.getParams().includes(40)) {
      this.setExtendedControl(!enable);
      return;
    }
    if (parser.privateMarker === 0x3E && isMode && parser.getIntermediates().length === 0) {
      for (const mode of parser.getParams()) { // rt_tdv_nd_mode, ND-1200 5.64
        if (mode === 1) this._beginWrap = enable;
        if (mode === 2) this.setEndOfLineWrap(enable);
        if (mode === 3) this.pageMode = enable;
      }
      return;
    }
    if (parser.finalByte === 0x6E) return; // CSI ? 5 n and CSI ? 6 n: no answer, as the C library
    this.baseSequence(parser);
  }

  /** The sequences shared with the other TDV types (TDVEmulatorBase, TerminalEmulatorBase). */
  protected baseSequence(parser: EscapeSequenceParser): void { super.handleCsiSequence(parser); }

  /**
   * CUP and the moves A to D (measured, host-sequences.json cup, move and csi; tdv_cursor): CSI H
   * goes home, CSI n H to column n of the first row, and a place off the screen is not held at the
   * edge: the whole sequence is ignored. An empty number, CSI ; 5 H, is taken as off the screen.
   */
  protected moveCursor(parser: EscapeSequenceParser): void {
    const p = parser.getParams();
    let row = this.cursor.row;
    let col = this.cursor.column;
    if (parser.finalByte === 0x48) {
      if (p.slice(0, 2).includes(0)) return;
      row = p.length >= 2 ? p[0] - 1 : 0;
      col = p.length >= 2 ? p[1] - 1 : (p[0] ?? 1) - 1;
    } else {
      const n = parser.getParam(0, 1);
      if (parser.finalByte === 0x41) row -= n;
      if (parser.finalByte === 0x42) row += n;
      if (parser.finalByte === 0x43) col += n;
      if (parser.finalByte === 0x44) col -= n;
    }
    if (row < 0 || row >= this.height || col < 0 || col >= this.width) return;
    this.place(row, col);
  }

  protected override handleCursorPositionReport(): string {
    const two = (n: number): string => String(n).padStart(2, '0');
    return `\x1b[${two(this.cursor.row + 1)};${two(this.cursor.column + 1)}R`;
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
   * display set. The C library's national_column in src/c/shared/terminal/tdv2200.c.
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
  private handleLamps(parser: EscapeSequenceParser, state: TDVMessageLampState): void {
    for (let i = Math.max(parser.paramCount, 1) - 1; i >= 0; i--) {
      const lamp = parser.getParam(i, 0);
      if (lamp > 8) break;
      if (lamp !== 0 || state === TDVMessageLampState.Off) this.messageLEDs.setState(lamp, state);
    }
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
   * store_bytes in src/c/shared/terminal/tdv2200.c, which rt_font_glyph draws by.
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
   * library's src/c/shared/terminal/tdv2200.c (measured,
   * src/shared/spec/tdv2200/host-sequences.json): the 7-bit byte on the main page; a national
   * position as its byte in the national store table, on page 1; bit 7 set after ESC N; 30-4F as
   * 80-9F and 50-6F as 00-1F after ESC O (U93 28D1); after ESC A to ESC L the byte - 20h + 40h x (n
   * mod 4) on page n / 4 + 1 (select_page). Bits 0-7 the byte, 8-9 the page; read before
   * handleCharacter clears the page of ESC A to ESC L.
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
    // Determine font number based on SS2/SS3 or active character set
    let fontNumber = 0;
    let mappedCodepoint = codepoint;
    const shift = this._characterSetManager.isSS2Active ? 2
      : this._characterSetManager.isSS3Active ? 3 : 0;
    // SS3 takes 30h to 6Fh, in Attr. 30h to 4Fh, and SS2 21h to 7Eh; any other character but space
    // does nothing (2215 8.5; U93 28D1, B-esc-4F; shift_accepts)
    if (shift !== 0 && codepoint !== 0x20) {
      const first = shift === 3 ? 0x30 : 0x21;
      const last = shift === 2 ? 0x7E : this._grm === 0 ? 0x4F : 0x6F;
      if (codepoint < first || codepoint > last) {
        this._characterSetManager.reset();
        return;
      }
    }
    const paged = this._pendingPage > 0;
    const stored = this.storedBytes(codepoint, shift);

    if (this._pendingPage > 0) {
      // after ESC A to ESC L: the stored byte, in font PAGE_FONT_FIRST + page - 1 (FontTDV2200)
      mappedCodepoint = ((codepoint - 0x20) + this._pendingPageAdd) & 0xFF;
      fontNumber = PAGE_FONT_FIRST + this._pendingPage - 1;
      this._pendingPage = 0;
    } else if (this._characterSetManager.isSS2Active) {
      const result = this._characterSetManager.processSingleShift2(codepoint);
      if (result && codepoint !== 0x20) { // a space from the second or third set is a space
        fontNumber = result.fontNumber;
        mappedCodepoint = result.mappedChar;
      }
    } else if (this._characterSetManager.isSS3Active) {
      const result = this._characterSetManager.processSingleShift3(codepoint);
      if (result && codepoint !== 0x20) {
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

    // Insert mode: shift existing characters right
    if (this.insertMode && this.cursor.column < this.width - 1) {
      this.insertCells(this.cursor.row, this.cursor.column, 1, this.width - 1);
    }

    // Write to buffer
    const cell = this.buffer.getCellRef(this.cursor.row, this.cursor.column);
    cell.codepoint = mappedCodepoint;
    // write_attrs: a wide row shows no rendition (2215 7.8.5); SGR 50 keeps the one of the place;
    // in Underline the characters between SO and SI take the UR rendition and the others none
    const lineSize = cell.attributes & LINE_SIZE_ATTRIBUTES;
    let shown: number = this.currentAttributes;
    if (cell.doubleWidth) shown = CharacterAttributes.None;
    else if (this._neutral) shown = cell.attributes;
    else if (this._grm === 1) shown = this._soActive ? UR_RENDITION[this._ur] : CharacterAttributes.None;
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
    // 23 December 2026; as margin_bell in src/c/shared/terminal/tdv2200.c. Double width not built
    // (B85).
    if (this.marginBell && this.cursor.column === 71 && !cell.doubleWidth) this.onBell.fire();

    // Advance cursor
    this.cursorRight();
  }

  /**
   * The terminal's own CLEAR, CTRL and the CLEAR key (F54, keyboard byte FB): nothing goes to the
   * host. Lamps 1 to 3 go out with Clear Lamps Both or Key (measured on the 9 S firmware on
   * 23 December 2026, case 5), a privacy message goes away, and a waiting print is given up;
   * rt_term_clear_key in src/c/shared/terminal/term.c.
   */
  clearKey(): void {
    if (this.clearLamps !== 2) this.lampsOneToThreeOut(); // Syn: only the SYN code does it
    this.messageClear();
    this.printClear();
  }

  /** The host bytes, one at a time as rt_parse in src/c/shared/terminal/parser.c takes them. */
  override processData(data: Uint8Array): void {
    for (let i = 0; i < data.length; i++) this.takeByte(data[i]);
    if (this._grm === 0) this.refreshFields();
    this.onInvalidated.fire();
  }

  private takeByte(received: number): void {
    if (this._message === MessageState.Shown || this._printWaiting) {
      this._waiting.push(received); // read after the CLEAR key
      return;
    }
    if (this._relayOn) {
      this.relayByte(received);
      return;
    }
    if (this._dleLeft > 0) {
      this.dleByte(received);
      return;
    }
    // The 9 S drops bit 7 of every byte (receive routine U93 2320; measured, B-high-*). In Attr.
    // 20h-7Eh that came with it go through the SO mapping 25F2 to a mark (A-high-*: A0h stores
    // 12/0F, C1h 11/0F).
    const byte = received & 0x7F;
    if (received >= 0x80 && this._grm === 0 && this._message === MessageState.None
      && this.parser.state === ParserState.Ground && byte >= 0x20 && byte <= 0x7E) {
      this.writeMark(byte);
      return;
    }
    if (this._message === MessageState.Reading) {
      this.messageByte(byte);
      return;
    }
    if (this._nextIsChar) {
      this._nextIsChar = false;
      if (byte < 0x20) {
        this.handleCharacter(byte);
        return;
      }
    }
    if (byte === 0x1B && this._grm === 0 && this._soActive) return; // 2215 4.2.3: ESC there is ignored
    if (!this.extendedControl) {
      this.byteWithoutExtendedControl(byte);
      return;
    }
    if (this.parser.state === ParserState.Escape && this.escapeByte(byte)) return;
    if (this.parser.state === ParserState.EscapeIntermediate
      && !escapeTakes(this.parser.getIntermediates()[0], byte) && byte !== 0x1B) {
      this.parser.reset(); // the ESC sequence was the two bytes; this one is ordinary input
    }
    if (byte !== 0x7F) this.parser.processOneByte(byte);
  }

  /** Extended Control off: ESC Q turns it on, the ESC of anything else is ignored (2215 3.1, 7.9.2). */
  private byteWithoutExtendedControl(byte: number): void {
    if (byte === 0x1B) {
      this._escape2115 = true;
      return;
    }
    const afterEscape = this._escape2115;
    this._escape2115 = false;
    if (afterEscape && byte === 0x51) this.setExtendedControl(true);
    else if (byte !== 0x7F) this.parser.processOneByte(byte);
  }

  /**
   * The byte after ESC where the TDV differs from a VT100: ESC ^ starts the privacy message, and
   * ESC ], ESC X and ESC _ are two bytes that do nothing, no string (measured, B-esc-5D, -58, -5F).
   */
  private escapeByte(byte: number): boolean {
    if (byte === 0x5E) {
      this.parser.reset();
      this.messageStart();
      return true;
    }
    if (byte === 0x5D || byte === 0x58 || byte === 0x5F) {
      this.parser.reset();
      return true;
    }
    return false;
  }

  // --- The privacy message, 2215 7.9.2 (src/c/shared/terminal/tdv_message.c) ---

  /** ESC ^: the last row is kept aside and blanked; the TDV 2200 writes at its cursor, there (2746). */
  private messageStart(): void {
    const last = this.height - 1;
    this._message = MessageState.Reading;
    this._messageEscape = false;
    this._messageLength = 0;
    this._messageCursor = { row: this.cursor.row, col: this.cursor.column };
    this._messageUnder = [];
    for (let col = 0; col < this.width; col++) {
      this._messageUnder.push(this.buffer.getCellRef(last, col).clone());
    }
    this.setRowWide(last, false);
    this.blankCells(last, 0, this.width - 1);
    if (!this.isNd1200) this.place(last, 0);
  }

  /** A byte of the message: only ESC \ ends it; the 9 S drops another ESC (U93 28F8). */
  private messageByte(byte: number): void {
    if (byte === 0x1B) {
      this._messageEscape = true;
      return;
    }
    const afterEscape = this._messageEscape;
    this._messageEscape = false;
    if (afterEscape && byte === 0x5C) {
      this._message = MessageState.Shown;
      return;
    }
    if (afterEscape && this.isNd1200) { // a new ESC sequence: the message is given up
      this.messageEnd();
      this.takeByte(0x1B);
      this.takeByte(byte);
      return;
    }
    if (byte < 0x20 || byte > 0x7E) return;
    const last = this.height - 1;
    const cell = this.buffer.getCellRef(last, Math.min(this._messageLength, this.width - 1));
    cell.codepoint = byte; // past the end the last place is written again
    cell.tdvStored = byte;
    if (this._messageLength < this.width) this._messageLength++;
    if (!this.isNd1200) this.place(last, this._messageLength);
  }

  private messageEnd(): void {
    this._message = MessageState.None;
    this._messageUnder.forEach((cell, col) => this.buffer.getCellRef(this.height - 1, col).copyFrom(cell));
    this._messageUnder = [];
  }

  /** The CLEAR key: the row and the cursor come back and the bytes that waited are carried out. */
  private messageClear(): void {
    if (this._message !== MessageState.Shown) return;
    this.messageEnd();
    if (!this.isNd1200) this.place(this._messageCursor.row, this._messageCursor.col);
    this.releaseWaiting();
  }

  private releaseWaiting(): void {
    const bytes = Uint8Array.from(this._waiting);
    this._waiting = [];
    this.processData(bytes);
  }

  // --- The printer (src/c/shared/terminal/tdv2200.c) ---

  /**
   * The CLEAR key while the printer took nothing: the terminal gives up on it (U32 83E0 clears
   * 5818, which ends the wait at 99C6) and reads the host's bytes again (rt_tdv_print_clear).
   */
  private printClear(): void {
    if (!this._printWaiting) return;
    this._printWaiting = false;
    this.releaseWaiting();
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

  /**
   * 2215 4.2.8: on the bottom row the page rolls in Roll, nothing happens in Page. Printer Mode Log
   * prints the row first (U93 257F calls U32 9587 before it moves; line_feed).
   */
  protected override handleLineFeed(): void {
    this.logRow();
    if (this.cursor.row === this.scrollBottom) {
      if (!this.pageMode) this.scrollUp();
    } else {
      this.place(this.cursor.row + 1, this.cursor.column);
    }
  }

  /** CSI Z: the tab stop before the cursor, or column 1 (measured, B-csi-5A; back_tab). */
  private backTab(): void {
    let col = this.cursor.column - 1;
    while (col > 0 && !this._tabStops[col]) col--;
    this.place(this.cursor.row, col);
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

  // --- Query/Response ---

  /** CSI > c, as the C library (marked_sequence). */
  protected override handleSecondaryDeviceAttributesQuery(): string {
    return '\x1b[>220;0;0c';
  }

  protected override handle2115CompatibilityMode(enable: boolean): void {
    this.setExtendedControl(!enable);
  }

  protected override get2115CompatibilityMode(): boolean {
    return this._compatibilityHandler.is2115CompatibilityMode;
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
 * low intensity, blink, inverse, underline, invisible, normal (k_rendition in
 * src/c/shared/terminal/tdv2200.c).
 */
const MARK_RENDITION: readonly number[] = [
  CharacterAttributes.Dim, CharacterAttributes.Blink, CharacterAttributes.Reverse,
  CharacterAttributes.Underline, CharacterAttributes.Hidden, CharacterAttributes.None,
];

/** The code a mark is stored with, ORed with 10h (U93 25F2); -1 for 30h-3Fh, not read (k_code). */
const MARK_CODE: readonly number[] = [0x02, -1, 0x01, 0x04, 0x0F, 0x00];

/** The 14 renditions of the UR switch, 2215 8.7.1 note 3 (k_ur in
 * src/c/shared/terminal/tdv_modes.c). */
const UND = CharacterAttributes.Underline;
const INV = CharacterAttributes.Reverse;
const LOW = CharacterAttributes.Dim;
const BLNK = CharacterAttributes.Blink;
const UR_RENDITION: readonly number[] = [
  UND, 0, INV, LOW, INV | LOW, INV | UND, UND | LOW, INV | LOW | UND,
  BLNK, INV | BLNK, LOW | BLNK, INV | LOW | BLNK, UND | BLNK, INV | UND | BLNK,
];

/** What one number of CSI m gives, 2215 8.7 (sgr_bit in src/c/shared/terminal/tdv_modes.c). */
const SGR_RENDITION: Readonly<Record<number, number>> = {
  2: LOW, 4: UND, 5: BLNK, 7: INV, 8: CharacterAttributes.Hidden,
};
