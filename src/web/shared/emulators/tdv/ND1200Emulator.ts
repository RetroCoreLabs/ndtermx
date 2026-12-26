/**
 * The ND-1200 type: the TDV 2200 plus the rectangle, work area and cursor commands of the ND-1200
 * manual (ND-12054-1). The TDV 2200/9 S drops them (its CSI table, U93 3EDB, and
 * src/shared/spec/tdv2200/host-sequences.json), so they are here only; RT_MODEL_ND1200 of the C
 * library.
 */
import { EscapeSequenceParser } from '../../parser/EscapeSequenceParser';
import { TDV2200Emulator } from './TDV2200Emulator';

export class ND1200Emulator extends TDV2200Emulator {
  protected override get isNd1200(): boolean { return true; }

  override getTerminalType(): string { return super.getTerminalType().replace('TDV2200', 'ND1200'); }

  protected override nd1200Sequence(parser: EscapeSequenceParser): boolean {
    const intermediates = parser.getIntermediates();
    if (intermediates.length > 0) {
      const columns = parser.finalByte === 0x40 || parser.finalByte === 0x41;
      if (intermediates.length === 1 && intermediates[0] === 0x20 && columns) {
        this.scrollColumns(parser.finalByte === 0x40, parser.getParam(0, 40));
      } else {
        this.baseSequence(parser);
      }
      return true;
    }
    switch (parser.finalByte) {
      case 0x70: this.areaLines(true, parser); return true; // p, NDILWA
      case 0x71: this.areaLines(false, parser); return true; // q, NDDLWA
      case 0x73: this.extentCharacters(true, parser); return true; // s, NDICHE
      case 0x74: this.extentCharacters(false, parser); return true; // t, NDDCHE
      case 0x63: this.reply('\x1b[?220;0c'); return true; // as the C library, nd1200_sequence
      case 0x64: case 0x66: case 0x72: case 0x45: case 0x46: case 0x47: // d f r E F G
      case 0x75: case 0x76: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: // u v z { | } ~
        this.baseSequence(parser);
        return true;
      case 0x55: case 0x69: return true; // U and i are the 9 S's own; ignored, as the C library
    }
    return false;
  }

  /** RI: with Page mode on and the cursor on the first line it is ignored (ND-1200 5.62). */
  protected override handleEscapeSequence(parser: EscapeSequenceParser): void {
    const isReverseIndex = parser.finalByte === 0x4D && parser.getIntermediates().length === 0;
    if (isReverseIndex && this.pageMode && this.cursor.row === this.scrollTop) return;
    super.handleEscapeSequence(parser);
  }

  /**
   * Whether Origin Mode holds the cursor in the work area: its upper left corner is then line 1,
   * column 1 (ND-1200 5.41; rt_tdv_bounded in src/c/shared/terminal/tdv_rect.c).
   */
  private get isBounded(): boolean { return this.originMode && this.workAreas.hasWorkArea; }

  /** The cursor moves in a work area (area_cursor in src/c/shared/terminal/tdv2200.c). */
  protected override moveCursor(parser: EscapeSequenceParser): void {
    if (!this.isBounded) {
      super.moveCursor(parser);
      return;
    }
    const area = this.workAreas.getCurrentWorkArea();
    const p = parser.getParams();
    const n = parser.getParam(0, 1);
    let row = this.cursor.row;
    let col = this.cursor.column;
    switch (parser.finalByte) {
      case 0x48:
        if (p.slice(0, 2).includes(0)) return;
        row = area.top + (p.length >= 2 ? p[0] - 1 : 0);
        col = area.left + (p.length >= 2 ? p[1] - 1 : (p[0] ?? 1) - 1);
        if (row > area.bottom || col > area.right) return;
        break;
      case 0x41: row = Math.max(row - n, area.top); break;
      case 0x42: row = Math.min(row + n, area.bottom); break;
      case 0x43:
        if (col + n > area.right && this.autoWrapMode) return; // the wrap there is not known
        col = Math.min(col + n, area.right);
        break;
      default:
        if (col - n < area.left) return;
        col -= n;
    }
    this.place(row, col);
  }

  /** NDILWA p and NDDLWA q, ND-1200 5.45 and 5.40: n lines from line m of the work area (area_lines). */
  private areaLines(insert: boolean, parser: EscapeSequenceParser): void {
    const area = this.workAreas.getCurrentWorkArea();
    const count = parser.getParam(0, 1);
    const line = area.top + parser.getParam(1, 1) - 1;
    if (line > area.bottom || count > area.bottom - area.top + 1) return;
    const top = this.editingPreceding ? area.top : line;
    const bottom = this.editingPreceding ? line : area.bottom;
    const down = insert !== this.editingPreceding;
    for (let i = 0; i <= bottom - top; i++) {
      const to = down ? bottom - i : top + i;
      const from = down ? to - count : to + count;
      if (from < top || from > bottom) {
        this.blankCells(to, area.left, area.right);
        continue;
      }
      for (let col = area.left; col <= area.right; col++) {
        this.buffer.getCellRef(to, col).copyFrom(this.buffer.getCellRef(from, col));
      }
    }
  }

  /** NDICHE s and NDDCHE t, ND-1200 5.44 and 5.39: up to column m, or ignored (extent_chars). */
  private extentCharacters(insert: boolean, parser: EscapeSequenceParser): void {
    const { row, column } = this.cursor;
    const count = parser.getParam(0, 1);
    const end = parser.getParam(1, this.width) - 1;
    if (end < column || end >= this.width || count > end - column + 1) return;
    if (insert) this.insertCells(row, column, count, end);
    else this.deleteCells(row, column, count, end);
  }

  /**
   * SL and SR, ND-1200 5.69 and 5.70: the columns move left or right, with Origin Mode only those
   * of the work area (rt_tdv_scroll_columns).
   */
  private scrollColumns(left: boolean, count: number): void {
    const area = this.isBounded ? this.workAreas.getCurrentWorkArea()
      : { top: 0, left: 0, bottom: this.height - 1, right: this.width - 1 };
    if (count < 1 || count > area.right - area.left + 1) return;
    for (let row = area.top; row <= area.bottom; row++) {
      if (left) this.deleteCells(row, area.left, count, area.right);
      else this.insertCells(row, area.left, count, area.right);
    }
  }
}
