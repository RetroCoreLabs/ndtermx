import { describe, it, expect } from 'vitest';
import { TDVWorkAreas } from '../../../shared/emulators/tdv/components/TDVWorkAreas';

describe('TDVWorkAreas', () => {
  it('should default to full screen', () => {
    const wa = new TDVWorkAreas(80, 24);
    const area = wa.getCurrentWorkArea();
    expect(area.left).toBe(0);
    expect(area.top).toBe(0);
    expect(area.right).toBe(79);
    expect(area.bottom).toBe(23);
  });

  it('should define a work area', () => {
    const wa = new TDVWorkAreas(80, 24);
    wa.defineWorkArea(5, 3, 40, 20);
    const area = wa.getCurrentWorkArea();
    expect(area.left).toBe(5);
    expect(area.top).toBe(3);
    expect(area.right).toBe(40);
    expect(area.bottom).toBe(20);
  });

  it('should normalize coordinates (swap if inverted)', () => {
    const wa = new TDVWorkAreas(80, 24);
    wa.defineWorkArea(40, 20, 5, 3); // Reversed
    const area = wa.getCurrentWorkArea();
    expect(area.left).toBe(5);
    expect(area.top).toBe(3);
    expect(area.right).toBe(40);
    expect(area.bottom).toBe(20);
  });

  it('should clamp to screen bounds', () => {
    const wa = new TDVWorkAreas(80, 24);
    wa.defineWorkArea(0, 0, 100, 50); // Exceeds screen
    const area = wa.getCurrentWorkArea();
    expect(area.right).toBe(79);
    expect(area.bottom).toBe(23);
  });

  /*
   * ND-12054-1 5.41 NDWA: "l1, c1 and l2, c2 specifies the coordinates of the upper left and lower
   * right corner of the rectangle respectively", and with Origin Mode "the upper left corner of the
   * work area becomes the home position with coordinates 1,1 ... the cursor cannot be placed outside
   * the work area". The home position is the corner l1,c1 itself, so the corners and the edges they
   * span are inside the work area. "l2 must be greater than or equal to l1, and c2 greater than or
   * equal to c1": a one-row or one-column work area is allowed, which only holds with the edges inside.
   */
  it('the corners and edges of the work area are inside it (ND-12054-1 5.41)', () => {
    const wa = new TDVWorkAreas(80, 24);
    wa.defineWorkArea(5, 3, 40, 20);
    expect(wa.isInWorkArea(10, 20)).toBe(true);
    expect(wa.isInWorkArea(3, 5)).toBe(true);   // upper left corner, the home position
    expect(wa.isInWorkArea(20, 40)).toBe(true); // lower right corner
    expect(wa.isInWorkArea(3, 20)).toBe(true);  // top edge
    expect(wa.isInWorkArea(20, 20)).toBe(true); // bottom edge
    expect(wa.isInWorkArea(10, 5)).toBe(true);  // left edge
    expect(wa.isInWorkArea(10, 40)).toBe(true); // right edge
    // Outside, one step past each edge
    expect(wa.isInWorkArea(2, 20)).toBe(false);
    expect(wa.isInWorkArea(21, 20)).toBe(false);
    expect(wa.isInWorkArea(10, 4)).toBe(false);
    expect(wa.isInWorkArea(10, 41)).toBe(false);
  });

  it('a one-row, one-column work area holds its one cell (ND-12054-1 5.41, l2 >= l1, c2 >= c1)', () => {
    const wa = new TDVWorkAreas(80, 24);
    wa.defineWorkArea(7, 4, 7, 4);
    expect(wa.isInWorkArea(4, 7)).toBe(true);
    expect(wa.isInWorkArea(4, 8)).toBe(false);
    expect(wa.isInWorkArea(5, 7)).toBe(false);
  });

  it('should get work area dimensions', () => {
    const wa = new TDVWorkAreas(80, 24);
    wa.defineWorkArea(5, 3, 40, 20);
    const dims = wa.getWorkAreaDimensions();
    expect(dims.width).toBe(36);  // 40 - 5 + 1
    expect(dims.height).toBe(18); // 20 - 3 + 1
  });

  it('should clear work area (revert to full screen)', () => {
    const wa = new TDVWorkAreas(80, 24);
    wa.defineWorkArea(5, 3, 40, 20);
    wa.clear();
    const area = wa.getCurrentWorkArea();
    expect(area.left).toBe(0);
    expect(area.top).toBe(0);
    expect(area.right).toBe(79);
    expect(area.bottom).toBe(23);
  });
});
