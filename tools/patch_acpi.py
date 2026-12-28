#!/usr/bin/env python3
"""Same-length AML fixes for the AS01 ACPI tables. Never writes to firmware.

  patch_acpi.py IN.aml OUT.aml [ac|touch|button|heartbeat|backlight|backlight-linux ...]   patch one table file
  patch_acpi.py --header                               print patches.h for tools/acpifix

This file is the only place the patch bytes live: the USB loader and the ROM
builder both take them from GROUPS.
"""
from pathlib import Path
from struct import unpack_from
import sys

from verify_stock import require


def aml(text):
    """Hex with '...' ASCII runs, e.g. "86 'ACAD' 0A 80"."""
    return b"".join(part.encode() if i % 2 else bytes.fromhex(part)
                    for i, part in enumerate(text.split("'")))


ACAD = aml("5B 82 42 04 'ACAD' 08 '_HID' 0D 'ACPI0003' 00 08 '_PCL' 12 06 01 '_SB_' 08 'XX00' 11 03 0A 03"
           "08 'ACDC' 0A FF 14 06 '_PSR' 00 14 09 '_STA' 00 A4 0A")
ADP1 = aml("'ADP1' 08 '_HID' 0D 'ACPI0003' 00 14 08")
ASEL_OLD = aml("14 48 04 'ASEL' 08"
               "70 0C 0000A500 'TP_R' 5B 22 0A 0A 70 0C 0000E500 'TP_I' 5B 22 01"
               "70 0C 0000E500 'TP_R' 5B 22 0A 05 70 0C 0000A500 'TP_I' 5B 22 0A 3C"
               "70 0C 001A0410 'TP_I'")
# Between ASEL and INTI: _CRS and _STA, moved but unchanged.
TOUCH_MIDDLE = bytes.fromhex(
    "144a075f4352530008574255461148060a648e1900010001020000010600801a"
    "060014005c5f53422e49324341008c2000010001000b00000000000017000019"
    "002300000020005c5f53422e4750494f008c2000010101000a00000000000017"
    "00001900230000005a005c5f53422e4750494f007900a45742554614095f5354"
    "4100a40a0f")
INTI_OLD = aml("14 10 'INTI' 08 70 0C 001A0410 'TP_I'")
INTO_OLD = aml("14 26 'INTO' 09 A0 0E 93 68 01 70 0C 0000E500 'TP_I'"
               "A1 10 A0 0E 93 68 00 70 0C 0000A500 'TP_I'")
# ASEL has no caller. Its body becomes Noop to make room.
ASEL_NEW = aml("14 41 04 'ASEL' 08") + b"\xA3" * 58
# TP_I = (TP_I & 0x1800) | 0x10040200
INTI_NEW = aml("14 1B 'INTI' 08 70 7D 7B 'TP_I' 0B 0018 00 0C 00020410 00 'TP_I'")
# TP_I = (TP_I & 0x1800) | 0x00A50000 | (Arg0 << 22)
INTO_NEW = aml("14 22 'INTO' 09 70 7D 7D 7B 'TP_I' 0B 0018 00 0C 0000A500 00 79 68 0A 16 00 00 'TP_I'")

# Backlight levels (PWM, 0-255), chosen from what the user saw on the real screen: 12 was too bright for the lowest
# setting, 3 too dark, 6 right, and 65 looked almost like 218. So each 10 % of the slider multiplies the level by 1.33,
# from 6 to 78, and the last 10 % goes up to the vendor's 218. Raise the lowest level if the screen flickers there.
BACKLIGHT_OLD = aml("'M460' 0D '           Min Input Signal Level = 0x%X\n' 00 'M295' 00 00 00 00 00")


def backlight(lowest, points):
    # ATIB = Buffer (0x100) { size, flags, error, AC 80 %, DC 50 %, lowest, highest, number of points, points }
    return (aml("70 11 22 0B 00 01 1E 00 00 00 00 50 32") + bytes([lowest, 218, len(points)])
            + bytes(sum(points, ())) + b"ATIB").ljust(len(BACKLIGHT_OLD), b"\xA3")


# AMD's power module, apparently the Windows driver: (slider percentage, level).
BACKLIGHT_WINDOWS = backlight(6, [(10, 8), (20, 11), (30, 14), (40, 19), (50, 25), (60, 33), (70, 44), (80, 59),
                                  (90, 78), (99, 197)])
# Linux 7.0 computes level = signal * percentage / 101 from (percentage, slider signal) and adds the lowest level
# twice. These points give the same levels as on Windows. A newer Linux with AMD's power module rejects them,
# because the last signal is above 218, and uses its own curve.
BACKLIGHT_LINUX = backlight(3, [(6, 26), (11, 51), (13, 76), (16, 102), (18, 128), (22, 153), (26, 178), (31, 204),
                                (38, 230), (101, 255)])

# group: (table signature, OEM table ID or None, [(old, new, exact number of matches)])
GROUPS = {
    # ACAD._PSR is empty, EC0.ADP1._PSR works: hide the first, show the second.
    "ac": (b"DSDT", None, [
        (ACAD + b"\x0F", ACAD + b"\x00", 1),
        (ADP1 + aml("'_STA' 00 A4 00"), ADP1 + aml("'XSTA' 00 A4 00"), 1),
        (aml("86 'ACAD' 0A 80"), aml("86 'ADP1' 0A 80"), 4),
    ]),
    # INTI/INTO must not set the GPIO interrupt bits owned by the GPIO driver.
    "touch": (b"DSDT", None, [
        (ASEL_OLD + TOUCH_MIDDLE + INTI_OLD + INTO_OLD,
         ASEL_NEW + TOUCH_MIDDLE + INTI_NEW + INTO_NEW, 1),
    ]),
    # Local0 &= One -> Local0 |= One in GPIO._EVT(0). Only for Modern Standby.
    "button": (b"SSDT", b"CPMGPIO0", [
        (aml("7B 60 01 60 A0"), aml("7D 60 01 60 A0"), 1),
    ]),
    # PMF.PMF1: M492 = M493 (60 s) -> M492 = Zero, so the OS sends no heartbeat. Function 4 is not in the
    # supported mask, only writes a debug code to port 80h, and returns nothing: Linux repeats it for ever
    # without acpi=strict and stops after the first with it.
    "heartbeat": (b"SSDT", b"CPMPMF\0\0", [
        (aml("70 'M493M492'"), aml("70 00 'M492' A3 A3 A3"), 1),
    ]),
    # ATIF function 10h tells the AMD driver to keep the backlight between 38 and 218 of 255, with a curve that
    # looks like AMD sample data. A debug print in AF16 makes room to answer with our own table. 218 stays.
    # The loader applies the first one for Windows and the second one for any other system.
    "backlight": (b"SSDT", b"CDFAAIG2", [
        (BACKLIGHT_OLD, BACKLIGHT_WINDOWS, 1),
    ]),
    "backlight-linux": (b"SSDT", b"CDFAAIG2", [
        (BACKLIGHT_OLD, BACKLIGHT_LINUX, 1),
    ]),
}

# Only for a ROM image (build_bios_acpi.py). The USB loader adds uphk.asl instead, so header() must not
# export this group. EC0.SECC, ECMD and ECWT have no caller; they make room for the method that UPEP calls:
#   Field (ECF2, ByteAcc, Lock, Preserve) { Offset (0xB0), UPFL, 8 }
#   Method (UPHK, 1) { If ((Arg0 & 5) == 5) { UPFL = 0x5A }  If (Arg0 == 4 || Arg0 == 8) { UPFL = Zero } }
# A ROM cannot tell the systems apart, so it gets the Windows backlight.
ROM_GROUPS = {g: v for g, v in GROUPS.items() if g != "backlight-linux"} | {
    "signal": (b"DSDT", None, [
        (aml("08 'OKEC' 00 14 0C 'SECC' 01 70 68 'RCMD' 14 06 'ECMD' 09"
             "14 24 'ECWT' 0A 70 5B 23 'ECMT' E8 03 60 A0 13 93 60 00 A0 08 'ECAV' 70 68 69 5B 27 'ECMT'"),
         aml("08 'OKEC' 00 5B 81 0E 'ECF2' 11 00 40 58 'UPFL' 08"
             "14 28 'UPHK' 01 A0 10 93 7B 68 0A 05 00 0A 05 70 0A 5A 'UPFL'"
             "A0 10 91 93 68 0A 04 93 68 0A 08 70 00 'UPFL'"), 1),
    ]),
}


def matches(table, group):
    signature, table_id, _ = (GROUPS | ROM_GROUPS)[group]
    return table[:4] == signature and table_id in (None, table[16:24])


def apply(table, group):
    require(len(table) >= 36 and unpack_from("<I", table, 4)[0] == len(table), "bad table length")
    require(sum(table) % 256 == 0, "bad table checksum")
    require(matches(table, group), f"wrong table for {group}")
    out = bytes(table)
    for old, new, count in (GROUPS | ROM_GROUPS)[group][2]:
        require(len(old) == len(new), "patch changes length")
        found = table.count(old)
        require(found == count, f"{group}: {found} matches, expected {count}"
                                + (" (already patched?)" if table.count(new) else ""))
        out = out.replace(old, new)
    out = bytearray(out)
    out[9] = (out[9] - sum(out)) % 256
    return bytes(out)


def header():
    lines = ["// Generated by tools/patch_acpi.py --header. Do not edit."]
    rows = []
    for g, (name, (_, _, patches)) in enumerate(GROUPS.items()):
        name = name.replace("-", "_")
        for i, (old, new, count) in enumerate(patches):
            for kind, data in (("old", old), ("new", new)):
                lines.append(f"static const u8 {name}{i}_{kind}[] = {{{','.join(map(str, data))}}};")
            rows.append(f"    {{{g}, {name}{i}_old, {name}{i}_new, sizeof {name}{i}_old, {count}}},")
    lines += ["static const Patch PATCHES[] = {", *rows, "};",
              "static const Group GROUPS[] = {"]
    for name, (signature, table_id, _) in GROUPS.items():
        table_id = (table_id or b"").decode().replace("\0", r"\0")  # C compares all 8 bytes
        lines.append(f'    {{"{name}", "{signature.decode()}", "{table_id}"}},')
    return "\n".join(lines + ["};"]) + "\n"


def main(argv):
    if argv[1:] == ["--header"]:
        print(header(), end="")
        return
    require(len(argv) >= 3, __doc__)
    table, target = Path(argv[1]).read_bytes(), Path(argv[2])
    groups = argv[3:] or [g for g in GROUPS if g in ROM_GROUPS and matches(table, g)]
    require(groups and set(groups) <= GROUPS.keys(), "no patch for this table")
    for group in groups:
        table = apply(table, group)
    with target.open("xb") as f:
        f.write(table)
    print(f"{target}: {', '.join(groups)}")


if __name__ == "__main__":
    try:
        main(sys.argv)
    except (OSError, ValueError) as error:
        sys.exit(f"ERROR: {error}")
