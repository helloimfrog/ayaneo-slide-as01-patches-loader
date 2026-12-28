"""Power button in Modern Standby. Loaded by tools/patch_acpi.py, which provides aml()."""

GROUPS = {
    # Local0 &= One -> Local0 |= One in GPIO._EVT(0). Only for Modern Standby.
    "button": (b"SSDT", b"CPMGPIO0", [
        (aml("7B 60 01 60 A0"), aml("7D 60 01 60 A0"), 1),
    ]),
}
