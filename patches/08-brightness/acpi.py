"""Brightness range and curve. Loaded by tools/patch_acpi.py, which provides aml()."""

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

GROUPS = {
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
