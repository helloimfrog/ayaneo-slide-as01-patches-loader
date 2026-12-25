#!/usr/bin/env python3
"""Draw font.bin, the two fixed-size fonts of the loader. Needs Pillow; run only to change the font.

  make_font.py JetBrainsMono-Medium.ttf     https://github.com/JetBrains/JetBrainsMono (v2.304, OFL-1.1)

Characters 20h-7Eh, 4 bits of coverage per pixel, left pixel in the high half: 24x48 first, then 16x32.
"""
from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont

out = b""
for width, height, size in ((24, 48, 36), (16, 32, 24)):
    font = ImageFont.truetype(sys.argv[1], size)
    ascent, descent = font.getmetrics()
    for code in range(0x20, 0x7F):
        cell = Image.new("L", (width, height))
        x = (width - font.getlength(chr(code))) / 2
        ImageDraw.Draw(cell).text((x, (height - ascent - descent) // 2), chr(code), 255, font)
        row = [round(v / 17) for v in cell.tobytes()]
        out += bytes(a << 4 | b for a, b in zip(row[::2], row[1::2]))
Path(__file__).with_name("font.bin").write_bytes(out)
print(len(out), "bytes")
