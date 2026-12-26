/**
 * Handles rectangle operations for TDV terminals.
 * Supports attribute manipulation, save/restore, and fill operations.
 * Port of C# TDVRectangleOperations.
 */

import { TerminalBuffer } from '../../../buffer/TerminalBuffer';
import { TerminalCell } from '../../../buffer/TerminalCell';
import { CharacterAttributes } from '../../../buffer/CharacterAttributes';

/** The aspects NDSAR resets */
const RENDITION_ASPECTS = CharacterAttributes.Bold | CharacterAttributes.Dim
  | CharacterAttributes.Italic | CharacterAttributes.Underline | CharacterAttributes.Blink
  | CharacterAttributes.RapidBlink | CharacterAttributes.Reverse | CharacterAttributes.Hidden
  | CharacterAttributes.Strikethrough;

/** Map the attribute numbers of the sequences to CharacterAttributes flags */
function aspectsFor(attributes: number[]): CharacterAttributes {
  let aspects: CharacterAttributes = CharacterAttributes.None;
  for (let i = 0; i < attributes.length; i++) {
    switch (attributes[i]) {
      case 2: aspects |= CharacterAttributes.Dim; break;
      case 4: aspects |= CharacterAttributes.Underline; break;
      case 5: aspects |= CharacterAttributes.Blink; break;
      case 7: aspects |= CharacterAttributes.Reverse; break;
      case 8: aspects |= CharacterAttributes.Hidden; break;
    }
  }
  return aspects;
}

function normalizeRectangle(
  x1: number, y1: number, x2: number, y2: number,
  maxWidth: number, maxHeight: number,
): { left: number; top: number; right: number; bottom: number } {
  return {
    left: Math.max(0, Math.min(x1, x2)),
    top: Math.max(0, Math.min(y1, y2)),
    right: Math.min(maxWidth - 1, Math.max(x1, x2)),
    bottom: Math.min(maxHeight - 1, Math.max(y1, y2)),
  };
}

export class TDVRectangleOperations {
  private _savedRectangles: Map<string, TerminalCell[][]> = new Map();

  /** NDSAR — Set attributes in rectangle; the ones the cells had are reset */
  setAttributeInRectangle(
    buffer: TerminalBuffer, attributes: number[], x1: number, y1: number, x2: number, y2: number,
  ): void {
    const { left, top, right, bottom } = normalizeRectangle(x1, y1, x2, y2, buffer.width, buffer.height);
    const aspects = aspectsFor(attributes);
    for (let row = top; row <= bottom; row++) {
      for (let col = left; col <= right; col++) {
        const cell = buffer.getCellRef(row, col);
        cell.attributes = (cell.attributes & ~RENDITION_ASPECTS) | aspects;
      }
    }
  }

  /** NDAAR — Add attributes in rectangle */
  addAttributeInRectangle(
    buffer: TerminalBuffer, attributes: number[], x1: number, y1: number, x2: number, y2: number,
  ): void {
    const { left, top, right, bottom } = normalizeRectangle(x1, y1, x2, y2, buffer.width, buffer.height);
    const aspects = aspectsFor(attributes);
    for (let row = top; row <= bottom; row++) {
      for (let col = left; col <= right; col++) {
        const cell = buffer.getCellRef(row, col);
        cell.attributes = cell.attributes | aspects;
      }
    }
  }

  /** NDRAR — Remove attributes in rectangle */
  removeAttributeInRectangle(
    buffer: TerminalBuffer, attributes: number[], x1: number, y1: number, x2: number, y2: number,
  ): void {
    const { left, top, right, bottom } = normalizeRectangle(x1, y1, x2, y2, buffer.width, buffer.height);
    const aspects = aspectsFor(attributes);
    for (let row = top; row <= bottom; row++) {
      for (let col = left; col <= right; col++) {
        const cell = buffer.getCellRef(row, col);
        cell.attributes = cell.attributes & ~aspects;
      }
    }
  }

  /** NDSREC — Save rectangle contents */
  saveRectangle(buffer: TerminalBuffer, x1: number, y1: number, x2: number, y2: number): void {
    const { left, top, right, bottom } = normalizeRectangle(x1, y1, x2, y2, buffer.width, buffer.height);
    const height = bottom - top + 1;
    const width = right - left + 1;
    const saved: TerminalCell[][] = [];
    for (let row = 0; row < height; row++) {
      const line: TerminalCell[] = [];
      for (let col = 0; col < width; col++) {
        line.push(buffer.getCell(top + row, left + col).clone());
      }
      saved.push(line);
    }
    const key = `${left},${top},${right},${bottom}`;
    this._savedRectangles.set(key, saved);
  }

  /** NDRREC — Restore rectangle at position */
  restoreRectangle(buffer: TerminalBuffer, x: number, y: number): void {
    // Get the most recently saved rectangle
    let lastKey: string | undefined;
    // Iterate to find last key (Map preserves insertion order)
    for (const key of this._savedRectangles.keys()) {
      lastKey = key;
    }
    if (!lastKey) return;

    const saved = this._savedRectangles.get(lastKey)!;
    const height = saved.length;
    if (height === 0) return;
    const width = saved[0].length;

    const startX = Math.max(0, Math.min(x, buffer.width - width));
    const startY = Math.max(0, Math.min(y, buffer.height - height));

    for (let row = 0; row < height; row++) {
      for (let col = 0; col < width; col++) {
        const destRow = startY + row;
        const destCol = startX + col;
        if (destRow < buffer.height && destCol < buffer.width) {
          buffer.setCell(destRow, destCol, saved[row][col]);
        }
      }
    }
  }

  /** NDFC — Fill character in rectangle */
  fillCharacterInRectangle(buffer: TerminalBuffer, character: number, x1: number, y1: number, x2: number, y2: number): void {
    const { left, top, right, bottom } = normalizeRectangle(x1, y1, x2, y2, buffer.width, buffer.height);
    for (let row = top; row <= bottom; row++) {
      for (let col = left; col <= right; col++) {
        const cell = buffer.getCellRef(row, col);
        cell.codepoint = character;
        cell.characterSet = 0;
      }
    }
  }

  /** Clear all saved rectangles */
  clear(): void {
    this._savedRectangles.clear();
  }
}
