#!/usr/bin/env python3
"""gen-tdv-tables.py - write tables of the TDV 2200/9 S program ROMs into c/src/tdv_sets.c.

The ROM files are not in this repository: their paths are given on the command line.

  U93 (965090-24 -1-, 16 KB, at 0000): the national store table at 2A2C-2B2B, read by
  national_store_index 2B2C as 2A2C + 16 x position + national column (RAM 5821); the 16
  positions are # $ % & ' @ [ \ ] ^ _ ` { | } ~ in that order (2B2D-2B62). 16 positions,
  16 columns.
  U32 (965094-24 -3-, 8 KB, at 8000): the printer table at 9A16-9E15, read by
  printer_char_translate 99E6 as 9A16 + 16 x character + national column (RAM 5821) for a
  character below 40h stored on page 1. 64 characters, 16 columns.

    python3 c/tools/gen-tdv-tables.py U32 U93           write the tables into c/src/tdv_sets.c
    python3 c/tools/gen-tdv-tables.py U32 U93 --verify  compare c/src/tdv_sets.c with the ROMs;
                                                        status 1 when anything differs
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
C_FILE = os.path.join(HERE, '..', 'src', 'tdv_sets.c')
BEGIN = '/* BEGIN gen-tdv-tables.py: do not edit by hand */\n'
END = '/* END gen-tdv-tables.py */\n'

U32_BASE = 0x8000
U32_SIZE = 0x2000
U93_SIZE = 0x4000


def table_text(name, comment, data, rows, address):
    lines = ['/* %s */\n' % comment,
             'const uint8_t %s[%d][16] =\n{\n' % (name, rows)]
    for row in range(rows):
        cells = ', '.join('0x%02Xu' % b for b in data[row * 16:(row + 1) * 16])
        lines.append('    {%s}, /* %04X */\n' % (cells, address + row * 16))
    lines.append('};\n')
    return ''.join(lines)


def block(u32, u93):
    store = table_text('g_rt_tdv_national_store',
                       'U93 2A2C-2B2B, the national store table: [position][national column]',
                       u93[0x2A2C:0x2A2C + 16 * 16], 16, 0x2A2C)
    start = 0x9A16 - U32_BASE
    printer = table_text('g_rt_tdv_printer',
                         'U32 9A16-9E15, the printer table: [character][national column]',
                         u32[start:start + 64 * 16], 64, 0x9A16)
    return BEGIN + '// clang-format off\n' + store + printer + '// clang-format on\n' + END


def read(path, size):
    with open(path, 'rb') as f:
        data = f.read()
    if len(data) != size:
        sys.exit('%s: %d bytes, expected %d' % (path, len(data), size))
    return data


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    u32 = read(sys.argv[1], U32_SIZE)
    u93 = read(sys.argv[2], U93_SIZE)
    with open(C_FILE, encoding='ascii') as f:
        text = f.read()
    want = block(u32, u93)
    if BEGIN in text:
        start = text.index(BEGIN)
        end = text.index(END, start) + len(END)
        now = text[start:end]
    else:
        start = end = len(text)
        now = ''
    if '--verify' in sys.argv[2:]:
        if now != want:
            print('c/src/tdv_sets.c differs from the ROM tables')
            return 1
        print('c/src/tdv_sets.c matches the ROM tables')
        return 0
    sep = '' if now else '\n'
    with open(C_FILE, 'w', encoding='ascii', newline='\n') as f:
        f.write(text[:start] + sep + want + text[end:])
    print('wrote', os.path.normpath(C_FILE))
    return 0


if __name__ == '__main__':
    sys.exit(main())
