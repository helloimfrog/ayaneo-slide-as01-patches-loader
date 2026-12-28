#!/usr/bin/env python3
"""Build an EC image with every patches/*/ec.py. Read AGENTS.md rules 2 and 3 before flashing.

  build_ec.py vendor/ec/ITE_Eii_00_AS01_A_V02001B.T6.bin OUT.bin
"""
from hashlib import sha256
from pathlib import Path
from runpy import run_path
import sys

from verify_stock import ROOT, require

STOCK = "c710986f9f89c84d27d386f3b618adbe53659239e55519199f7c3f138f4282cb"
# folder of the fix: [(file offset, old bytes, new bytes, reason)]
FIXES = {file.parent.name: run_path(str(file))["PATCHES"] for file in sorted(ROOT.glob("patches/*/ec.py"))}
PATCHES = sum(FIXES.values(), [])


def build(image, patches=PATCHES):
    require(len(image) == 0x20000, "expected 131072 bytes")
    require(sha256(image).hexdigest() == STOCK, "input is not the vendor EC image V02001B")
    out = bytearray(image)
    for at, old, new, _ in patches:
        require(len(old) == len(new) and out[at:at + len(old)] == old, f"old bytes differ at {at:#x}")
        out[at:at + len(new)] = new
    return bytes(out)


def main(argv):
    require(len(argv) == 3, __doc__)
    source, target = Path(argv[1]), Path(argv[2])
    out = build(source.read_bytes())
    with target.open("xb") as file:  # refuses to overwrite
        file.write(out)
    for at, old, new, why in PATCHES:
        print(f"{at:#07x}  {old.hex()} -> {new.hex()}  {why}")
    print("input ", STOCK)
    print("output", sha256(out).hexdigest())


if __name__ == "__main__":
    try:
        main(sys.argv)
    except (ValueError, OSError) as error:
        sys.exit(f"ERROR: {error}")
