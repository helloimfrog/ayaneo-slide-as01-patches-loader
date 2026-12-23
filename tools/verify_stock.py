#!/usr/bin/env python3
"""Read-only checks for the two AS01 vendor packages. No hardware access."""
from hashlib import sha256
from pathlib import Path
from struct import unpack_from
import sys

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SMALL = (0x525000, 0x534000, 0x9B4000, 0x9C3000)
LARGE = (0x528000, 0x9B7000)
SLOT_A, SLOT_B, SLOT_SIZE = 0x125000, 0x5B4000, 0x48F000  # PSP L2 + BIOS L2
# UMA MiB, NB Azalia, five distinguishing bytes in the large APCB.
VARIANTS = {
    "16G": (3072, 0,    "21 95 02 00 aa"),
    "32G": (6144, 0x0F, "21 b5 0a 48 aa"),
    "64G": (6144, 0x0F, "29 f5 49 51 b4"),
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def u32(data, offset):
    return unpack_from("<I", data, offset)[0]


def apcb(rom, offsets, length):
    reference = rom[offsets[0]:offsets[0] + length]
    for base in offsets:
        block = rom[base:base + length]
        label = f"APCB @ {base:#x}"
        require(block[:4] == b"APCB" and u32(block, 8) == length, label + " header")
        require(sum(block) % 256 == 0, label + " checksum")
        require(block == reference, label + " differs from first copy")
    return reference


def check_bios(rom, variant):
    uma, azalia, memory = VARIANTS[variant]
    require(len(rom) == 0x2000000, "expected 32 MiB")
    small = apcb(rom, SMALL, 0x128)
    large = apcb(rom, LARGE, 0x169C)
    require(unpack_from("<II", small, 0x118) == (0x37B1F8CF, uma), "UMA token")
    require(unpack_from("<II", large, 0x1654) == (0x37B1F8CF, 0x20), "large APCB token")
    fields = bytes(large[i] for i in (0x895, 0x896, 0x89C, 0x8A0, 0x8A8))
    require(fields == bytes.fromhex(memory), "RAM variant mismatch")
    part = b"MT62F1G32D2DS-026 WT"
    require(large[0x581:0x595] == part, "common part number")
    require(large[0x971:0x985] == (part if variant == "16G" else bytes(20)), "part number")
    base = 0x19C0804
    require(rom[base-12:base] == b"AmdSetupPHX\0", "StdDefaults name")
    require(u32(rom, base + 0x17E) == uma and rom[base + 0x184] == azalia, "StdDefaults values")
    require(rom[SLOT_A:SLOT_A + SLOT_SIZE] == rom[SLOT_B:SLOT_B + SLOT_SIZE], "slot A and slot B differ")
    require(rom[0x1A00000:0x1D00000] == rom[0x1D00000:], "PEI copies differ")
    print(f"{variant}: 6 APCBs OK, UMA {uma} MiB, StdDefaults OK, slots A/B and PEI copies identical")


def main():
    entries = (TOOLS / "stock.sha256").read_text(encoding="utf-8").splitlines()
    seen = set()
    variants = set()
    for entry in entries:
        digest, name = entry.split("  ", 1)
        path = ROOT / name
        require(name not in seen, f"duplicate manifest entry: {name}")
        seen.add(name)
        data = path.read_bytes()
        require(sha256(data).hexdigest() == digest, f"SHA-256 mismatch: {name}")
        if path.name.startswith("E.AS01_"):
            variant = path.parent.name
            require(variant in VARIANTS, f"unexpected variant: {variant}")
            check_bios(data, variant)
            variants.add(variant)
        elif path.suffix == ".bin":
            require(len(data) == 0x20000, f"expected 128 KiB: {name}")
    require(len(seen) == 17 and variants == VARIANTS.keys(), "incomplete manifest")
    print(f"OK: {len(seen)} listed files match stock.sha256. Static checks only.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as exc:
        sys.exit(f"STOP: {exc}")
