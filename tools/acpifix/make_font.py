#!/usr/bin/env python3
"""Write font.bin, the font of the loader: GNU Unifont, taken from the file that GRUB loads on Ubuntu.
Run only to change the font.

  make_font.py unicode.pf2     /usr/share/grub/unicode.pf2 of Ubuntu's grub-common 2.12-1ubuntu7.3, SHA-256
                               662eb86fc1ea89635e4bba8413590b79eb714ade5a2b5a5aa3dc5cf5f53a4463

Characters 20h-7Eh, 16 bytes each, one byte per row of 8 dots, left dot in the high bit.
"""
from pathlib import Path
from struct import unpack_from
import sys

pf2 = Path(sys.argv[1]).read_bytes()
sections, at = {}, 0
while pf2[at:at + 4] != b"DATA":
    size, = unpack_from(">I", pf2, at + 4)
    sections[pf2[at:at + 4]] = pf2[at + 8:at + 8 + size]
    at += 8 + size
index = {code: (flags, offset) for code, flags, offset in
         (unpack_from(">IBI", sections[b"CHIX"], i) for i in range(0, len(sections[b"CHIX"]), 9))}
ascent, = unpack_from(">H", sections[b"ASCE"])

out = b""
for code in range(0x20, 0x7F):
    flags, offset = index[code]
    width, height, x, y, advance = unpack_from(">HHhhh", pf2, offset)
    top = ascent - y - height
    if flags or advance != 8 or not (0 <= x <= 8 - width and 0 <= top <= 16 - height):
        sys.exit(f"character {code:02X}h does not fit in 8x16")
    cell = [0] * 16
    for i in range(width * height):  # the rows follow each other without padding
        if pf2[offset + 10 + i // 8] >> 7 - i % 8 & 1:
            cell[top + i // width] |= 0x80 >> x + i % width
    out += bytes(cell)
Path(__file__).with_name("font.bin").write_bytes(out)
print(len(out), "bytes")
