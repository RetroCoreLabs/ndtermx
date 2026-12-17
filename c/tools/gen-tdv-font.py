#!/usr/bin/env python3
"""gen-tdv-font.py - write c/src/font_tdv2200.c from the TDV 2200/9 S character ROM U63.

The ROM (965115 -2-, 16 KB) holds 1024 pictures of 16 bytes, one byte a scan line, bit 7 the
left dot; scan lines 15 and 16 are empty and are not kept. After the 1024 come O with dots and
sharp s, which the terminal does not have (drawn by hand, taken from the file as it is now).
The ROM file is not in this repository: its path is given on the command line.

    python3 c/tools/gen-tdv-font.py ROMFILE           write c/src/font_tdv2200.c
    python3 c/tools/gen-tdv-font.py ROMFILE --verify  rebuild ROM bytes from the C file in a
                                                      temporary folder, compare them with ROMFILE
                                                      and with spec/tdv2200/font/u63-block0.json,
                                                      then delete them; status 1 when they differ
"""

import json
import os
import re
import sys
import tempfile

PICTURES = 1024
ROM_ROWS = 16
ROWS = 14  # RT_TDV_HEIGHT

HERE = os.path.dirname(os.path.abspath(__file__))
C_FILE = os.path.join(HERE, '..', 'src', 'font_tdv2200.c')
BLOCK0 = os.path.join(HERE, '..', '..', 'spec', 'tdv2200', 'font', 'u63-block0.json')


def table_of(path):
    """The rows of every glyph in a C file of this generator, in order."""
    with open(path, encoding='ascii') as f:
        return [[int(x, 16) for x in re.findall(r'0x([0-9A-F]{2})', line)]
                for line in f if line.strip().startswith('{0x')]


def write(rom):
    glyphs = []
    for n in range(PICTURES):
        picture = rom[n * ROM_ROWS:(n + 1) * ROM_ROWS]
        if any(picture[ROWS:]):
            sys.exit('picture %03Xh has dots below scan line %d' % (n, ROWS))
        glyphs.append(list(picture[:ROWS]))
    old = table_of(C_FILE)
    drawn = old[-2:]  # O with dots, sharp s
    if len(drawn) != 2 or any(len(g) != ROWS for g in drawn):
        sys.exit('the two drawn glyphs are not at the end of ' + C_FILE)
    names = ['O with dots (drawn)', 'sharp s (drawn)']
    out = ['/*',
           ' * font_tdv2200.c - the character ROM U63 (965115 -2-) of the TDV 2200/9 S: 1024 pictures in',
           ' * ROM order, then O with dots and sharp s, which it lacks.',
           ' *',
           ' * SPDX-License-Identifier: MIT',
           ' * Copyright (c) 2026 RetroTerm Contributors',
           ' *',
           ' * Written by c/tools/gen-tdv-font.py from the ROM file; not edited by hand. One byte a row,',
           ' * the left pixel is bit 7; scan lines 15 and 16 of the ROM are empty and left out.',
           ' */',
           '#include "font_internal.h"',
           '',
           '// clang-format off',
           'const uint8_t g_rt_font_tdv2200[RT_TDV_GLYPHS][RT_TDV_HEIGHT] =',
           '{']
    for n, rows in enumerate(glyphs + drawn):
        name = '%03Xh' % n if n < PICTURES else names[n - PICTURES]
        out.append('    {%s}, /* %s */' % (', '.join('0x%02X' % b for b in rows), name))
    out += ['};', '// clang-format on', '']
    with open(C_FILE, 'w', encoding='ascii', newline='\n') as f:
        f.write('\n'.join(out))
    print('wrote', os.path.normpath(C_FILE))


def verify(rom):
    table = table_of(C_FILE)
    status = 0
    with tempfile.TemporaryDirectory() as folder:  # deleted when done
        rebuilt_path = os.path.join(folder, 'u63-from-c.bin')
        with open(rebuilt_path, 'wb') as f:
            for rows in table[:PICTURES]:
                f.write(bytes(rows) + bytes(ROM_ROWS - ROWS))
        with open(rebuilt_path, 'rb') as f:
            rebuilt = f.read()
    if rebuilt == rom:
        print('C file: all %d ROM bytes the same' % len(rom))
    else:
        bad = [n for n in range(PICTURES) if rebuilt[n * 16:(n + 1) * 16] != rom[n * 16:(n + 1) * 16]]
        print('C file: %d pictures differ, first %s' % (len(bad), ['%03Xh' % n for n in bad[:8]]))
        status = 1
    with open(BLOCK0, encoding='utf-8') as f:
        block0 = json.load(f)
    joined = bytes.fromhex(''.join(block0['glyphs']))
    same = (len(block0['glyphs']) == 256) and (joined == rom[:len(joined)])
    print('u63-block0.json: %s the first 4 KB of the ROM' % ('same as' if same else 'NOT the same as'))
    status = status if same else 1
    return status


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    with open(sys.argv[1], 'rb') as f:
        rom = f.read()
    if len(rom) != PICTURES * ROM_ROWS:
        sys.exit('%s: %d bytes, a 965115 ROM has %d' % (sys.argv[1], len(rom), PICTURES * ROM_ROWS))
    if '--verify' in sys.argv[2:]:
        sys.exit(verify(rom))
    write(rom)


if __name__ == '__main__':
    main()
