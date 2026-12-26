#!/usr/bin/env python3
# td720-lightpen-test.py - test the TDV 2200's TD720 light pen from the host side.
#
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RetroTerm Contributors
#
# Run it in a TDV 2200 terminal with the graphics board, for example:
#   ndtermx --exec python3 src/c/tools/td720-lightpen-test.py
# It draws a frame and a cross on the board picture, arms the light pen and waits for one hit
# (in ndtermx: a mouse click on the screen), then prints the report: '@', X high, X low, Y high,
# Y low (each (v >> 5) + 20h and (v & 1Fh) + 20h, X first), and the end byte CR. The bytes are
# those of the TD720 board ROM 067141 as the C# RetroTerm ports them: US starts graphics, GS
# draws, ESC " 1 q selects the pen, ESC SUB waits for the hit (1EB1), CAN ends graphics.
# After each hit it marks the spot, prints the report on the text screen and arms the pen again
# at once, as a host follows a pen (the board itself gives one hit per ESC SUB, 1EB1). Q quits.

import os
import sys
import termios
import tty

US, GS, ESC, CAN, SUB = b'\x1f', b'\x1d', b'\x1b', b'\x18', b'\x1a'


def point(x, y):
    """The four address bytes of a Tektronix point (10 bits a side): high Y, low Y, high X,
    low X."""
    return bytes([0x20 | (y >> 5), 0x60 | (y & 31), 0x20 | (x >> 5), 0x40 | (x & 31)])


def line(points):
    """GS, then the points: the first moves, the rest draw."""
    return GS + b''.join(point(x, y) for x, y in points)


def start():
    out = sys.stdout.buffer
    # ESC FF in graphics erases the picture and the text screen (U61 02DB, U32 9754)
    out.write(US + ESC + b'\x0c')
    out.write(line([(0, 0), (1023, 0), (1023, 779), (0, 779), (0, 0)]))  # the frame
    out.write(line([(462, 390), (562, 390)]) + line([(512, 340), (512, 440)]))  # a cross
    out.write(US + b'CLICK ANYWHERE, Q QUITS')  # board text at the last point
    out.flush()


def arm():
    """US (graphics), then the light pen and wait for one hit."""
    sys.stdout.buffer.write(US + ESC + b'"1q' + ESC + SUB)
    sys.stdout.buffer.flush()


def mark(x, y):
    """A small cross on the picture where the hit was, in Tektronix units."""
    sys.stdout.buffer.write(US + line([(x - 8, y), (x + 8, y)]) + line([(x, y - 8), (x, y + 8)]))


def read_report(fd):
    """Bytes up to and with the CR that ends the report; None when Q is pressed instead."""
    got = b''
    while not got.endswith(b'\r') and len(got) < 16:
        b = os.read(fd, 1)
        if not got and b in (b'q', b'Q'):
            return None
        if got or b == b'@':
            got += b
    return got


def decode(r):
    if len(r) < 5 or r[0] != 0x40:
        return 'not a light pen report'
    x = ((r[1] - 0x20) << 5) | (r[2] - 0x20)
    y = ((r[3] - 0x20) << 5) | (r[4] - 0x20)
    # Tektronix units unless ESC " 5 ; 1 h; the board dot is x * 719 / 1023, y * 335 / 779
    return 'x %d y %d (Tektronix units; board dot %d, %d)' % (
        x, y, (x * 719 + 511) // 1023, (y * 335 + 389) // 779)


def position(r):
    return ((r[1] - 0x20) << 5) | (r[2] - 0x20), ((r[3] - 0x20) << 5) | (r[4] - 0x20)


def main():
    fd = sys.stdin.fileno()
    saved = termios.tcgetattr(fd)
    try:
        tty.setraw(fd)
        start()
        last = None  # the last hit, Tektronix units
        while True:
            arm()
            report = read_report(fd)
            if report is None:
                break
            sys.stdout.buffer.write(CAN)  # back to text for the line
            sys.stdout.write('report: %s  %s\r\n' % (
                ' '.join('%02X' % b for b in report), decode(report)))
            if len(report) >= 5 and report[0] == 0x40:
                here = position(report)
                mark(*here)
                if last is not None:
                    # a line from the last hit to this one, drawn from the reported numbers
                    # only (Ronny, 10 December 2026): it must end in the middle of both crosses
                    sys.stdout.buffer.write(US + line([last, here]))
                last = here
            sys.stdout.flush()
        sys.stdout.buffer.write(CAN)
        sys.stdout.flush()
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, saved)


if __name__ == '__main__':
    main()
