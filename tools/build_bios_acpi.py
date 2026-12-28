#!/usr/bin/env python3
"""Build a BIOS image with the ACPI fixes from patch_acpi.py. DO NOT FLASH IT.

  build_bios_acpi.py IN.rom OUT.rom [ac touch button heartbeat backlight signal]   default: all

The change breaks the Aptio capsule signature and the main FV has no backup
copy. OUT must be inside an as01-dump-*/ directory: it holds the Windows key and
fTPM data of the input dump. "button" needs Modern Standby enabled in Setup.
"signal" tells the modified EC (AGENTS.md 5.10) that the OS is in standby.
"""
from hashlib import sha256
from pathlib import Path
import lzma
import sys

from patch_acpi import ROM_GROUPS, apply
from verify_stock import require

# Main FV up to the Windows key area; the same in the 32G vendor ROM and dump.
FV = slice(0x1000000, 0x19B0000)
FV_SHA256 = "b2bcac5181f2227df1d819c86fabc36b7ca7e8e4ccc34d55774d6da0a80c4889"
# LZMA stream in FFS 9E21FD93 (0x10D25C0): fixed-size section, no data checksum.
START, END = 0x10D25F0, 0x12523E4
HEADER = bytes.fromhex("5d00000001") + (0x5BD010).to_bytes(8, "little")
DSDT = 0x4927CC, 34326  # offset and size in the decompressed FV
TABLES = {"ac": DSDT, "touch": DSDT, "button": (0x50BF4C, 3477), "heartbeat": (0x487CBC, 5092),
          "backlight": (0x559A3C, 10887), "signal": DSDT}


def unpack(rom):
    decoder = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE)
    data = decoder.decompress(rom[START:END])
    require(len(data) == 0x5BD010, "unexpected decompressed size")
    return data


def pack(data):
    filters = [{"id": lzma.FILTER_LZMA1, "dict_size": 0x1000000, "lc": 3, "lp": 0, "pb": 2,
                "mode": lzma.MODE_NORMAL, "nice_len": 273, "mf": lzma.MF_BT4, "depth": 1000}]
    # Python writes "unknown size" in the header; the firmware needs the real one.
    stream = HEADER + lzma.compress(data, lzma.FORMAT_ALONE, filters=filters)[13:]
    require(len(stream) <= END - START, "compressed data does not fit")
    return stream.ljust(END - START, b"\0")


def build(rom, groups):
    require(len(rom) == 0x2000000, "expected 32 MiB")
    require(sha256(rom[FV]).hexdigest() == FV_SHA256, "main FV is not the known 32G version")
    require(rom[START:START + 13] == HEADER, "LZMA header")
    old = unpack(rom)
    new = bytearray(old)
    for group in groups:
        start, size = TABLES[group]
        new[start:start + size] = apply(bytes(new[start:start + size]), group)
    out = rom[:START] + pack(bytes(new)) + rom[END:]
    require(len(out) == len(rom) and unpack(out) == new, "verification failed")
    return out, [(i, a, b) for i, (a, b) in enumerate(zip(old, new)) if a != b]


def main(argv):
    require(len(argv) >= 3, __doc__)
    source, target, groups = Path(argv[1]), Path(argv[2]), argv[3:] or list(ROM_GROUPS)
    require(set(groups) <= ROM_GROUPS.keys() and len(set(groups)) == len(groups), "unknown group")
    require(any(p.name.startswith("as01-dump-") for p in target.resolve().parents),
            "output must be inside an as01-dump-*/ directory")
    rom = source.read_bytes()
    out, changes = build(rom, groups)
    with target.open("xb") as f:
        f.write(out)
    print(f"in  {sha256(rom).hexdigest()}\nout {sha256(out).hexdigest()}")
    print(f"{', '.join(groups)}: {len(changes)} bytes changed in the decompressed FV")
    for offset, a, b in changes:
        print(f"  {offset:06X}: {a:02X} -> {b:02X}")
    print("DO NOT FLASH: capsule signature is broken, PSB state unknown, never tested.")


if __name__ == "__main__":
    try:
        main(sys.argv)
    except (OSError, ValueError, lzma.LZMAError) as error:
        sys.exit(f"ERROR: {error}")
