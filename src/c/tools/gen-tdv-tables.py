#!/usr/bin/env python3
"""gen-tdv-tables.py - write tables of the TDV 2200/9 S program ROMs into
src/c/shared/terminal/tdv_sets.c, and the national store table and the printer table also into
src/web/shared/emulators/tdv/TDV2200NationalStore.ts (the web version).

The ROM files are not in this repository: their paths are given on the command line.

  U93 (965090-24 -1-, 16 KB, at 0000): the national store table at 2A2C-2B2B, read by
  national_store_index 2B2C as 2A2C + 16 x position + national column (RAM 5821); the 16
  positions are # $ % & ' @ [ \ ] ^ _ ` { | } ~ in that order (2B2D-2B62). 16 positions,
  16 columns.
  U32 (965094-24 -3-, 8 KB, at 8000): the printer table at 9A16-9E15, read by
  printer_char_translate 99E6 as 9A16 + 16 x character + national column (RAM 5821) for a
  character below 40h stored on page 1. 64 characters, 16 columns.

    python3 src/c/tools/gen-tdv-tables.py U32 U93           write the tables into tdv_sets.c
                                                        and TDV2200NationalStore.ts
    python3 src/c/tools/gen-tdv-tables.py U32 U93 --verify  compare both files with the ROMs;
                                                        status 1 when anything differs
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
C_FILE = os.path.join(HERE, '..', 'shared', 'terminal', 'tdv_sets.c')
BEGIN = '/* BEGIN gen-tdv-tables.py: do not edit by hand */\n'
END = '/* END gen-tdv-tables.py */\n'
TS_FILE = os.path.join(HERE, '..', '..', 'web', 'shared', 'emulators', 'tdv',
                       'TDV2200NationalStore.ts')
TS_BEGIN = '// BEGIN gen-tdv-tables.py: do not edit by hand\n'
TS_END = '// END gen-tdv-tables.py\n'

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


def ts_block(u32, u93):
    """The national store table, U93 2A2C-2B2B, and the printer table, U32 9A16-9E15, as the TS
    constants NATIONAL_STORE and PRINTER_TABLE."""
    lines = [TS_BEGIN, '// prettier-ignore\n',
             '/** U93 2A2C-2B2B, the national store table: [position][national column] */\n',
             'export const NATIONAL_STORE: readonly (readonly number[])[] = [\n']
    for row in range(16):
        data = u93[0x2A2C + row * 16:0x2A2C + (row + 1) * 16]
        cells = ', '.join('0x%02X' % b for b in data)
        lines.append('  [%s], // %04X\n' % (cells, 0x2A2C + row * 16))
    lines.append('];\n')
    lines.append('// prettier-ignore\n')
    lines.append('/** U32 9A16-9E15, the printer table: [character][national column] */\n')
    lines.append('export const PRINTER_TABLE: readonly (readonly number[])[] = [\n')
    start = 0x9A16 - U32_BASE
    for row in range(64):
        data = u32[start + row * 16:start + (row + 1) * 16]
        cells = ', '.join('0x%02X' % b for b in data)
        lines.append('  [%s], // %04X\n' % (cells, 0x9A16 + row * 16))
    lines.append('];\n')
    lines.append(TS_END)
    return ''.join(lines)


def replace_block(path, begin, end, want, verify):
    """Put want between begin and end of the file (appended when it has none); with verify only
    compare. True when the file has (or now has) the block."""
    with open(path, encoding='utf-8') as f:
        text = f.read()
    if begin in text:
        start = text.index(begin)
        stop = text.index(end, start) + len(end)
        now = text[start:stop]
    else:
        start = stop = len(text)
        now = ''
    if verify:
        return now == want
    sep = '' if now else '\n'
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text[:start] + sep + want + text[stop:])
    print('wrote', os.path.normpath(path))
    return True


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
    verify = '--verify' in sys.argv[3:]
    same = replace_block(C_FILE, BEGIN, END, block(u32, u93), verify)
    same_ts = replace_block(TS_FILE, TS_BEGIN, TS_END, ts_block(u32, u93), verify)
    if verify:
        print('src/c/shared/terminal/tdv_sets.c %s the ROM tables' % ('matches' if same else 'differs from'))
        print('src/web/shared/emulators/tdv/TDV2200NationalStore.ts %s the ROM tables' %
              ('matches' if same_ts else 'differs from'))
        return 0 if (same and same_ts) else 1
    return 0

if __name__ == '__main__':
    sys.exit(main())
