"""Show the AC adapter that works, hide the one that does not. Loaded by tools/patch_acpi.py, which provides aml()."""

ACAD = aml("5B 82 42 04 'ACAD' 08 '_HID' 0D 'ACPI0003' 00 08 '_PCL' 12 06 01 '_SB_' 08 'XX00' 11 03 0A 03"
           "08 'ACDC' 0A FF 14 06 '_PSR' 00 14 09 '_STA' 00 A4 0A")
ADP1 = aml("'ADP1' 08 '_HID' 0D 'ACPI0003' 00 14 08")

GROUPS = {
    # ACAD._PSR is empty, EC0.ADP1._PSR works: hide the first, show the second.
    "ac": (b"DSDT", None, [
        (ACAD + b"\x0F", ACAD + b"\x00", 1),
        (ADP1 + aml("'_STA' 00 A4 00"), ADP1 + aml("'XSTA' 00 A4 00"), 1),
        (aml("86 'ACAD' 0A 80"), aml("86 'ADP1' 0A 80"), 4),
    ]),
}
