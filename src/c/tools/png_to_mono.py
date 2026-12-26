#!/usr/bin/env python3
"""Turn a black-on-white PNG into a C table of 1-bit rows: black is a lit pixel, white is
nothing (Ronny, 11 December 2026, for the ND logo of the screen saver).

Usage: png_to_mono.py IN.png NAME OUT.c
Writes NAME_WIDTH, NAME_HEIGHT and NAME_bits[] (rows of (width + 7) / 8 bytes, bit 7 the left
pixel, as RT_PIXEL_MONO1). Needs Pillow."""
import sys

from PIL import Image


def main():
    src, name, out = sys.argv[1], sys.argv[2], sys.argv[3]
    im = Image.open(src).convert("L")
    w, h = im.size
    row_bytes = (w + 7) // 8
    lines = []
    for y in range(h):
        row = bytearray(row_bytes)
        for x in range(w):
            if im.getpixel((x, y)) < 128:  # black: lit
                row[x // 8] |= 0x80 >> (x % 8)
        lines.append("    " + ", ".join("0x%02Xu" % b for b in row) + ",")
    with open(out, "w", newline="\n") as f:
        f.write("/*\n * %s - made by src/c/tools/png_to_mono.py from %s; do not edit.\n"
                " *\n * SPDX-License-Identifier: MIT\n * Copyright (c) 2026 RetroTerm Contributors\n */\n"
                % (out.split("/")[-1], src.split("/")[-1]))
        f.write('#include "%s.h"\n\n' % name.lower())
        f.write("// clang-format off\nconst uint8_t g_%s_bits[%d * %d] = {\n" % (name.lower(), h, row_bytes))
        f.write("\n".join(lines) + "\n};\n// clang-format on\n")


if __name__ == "__main__":
    main()
