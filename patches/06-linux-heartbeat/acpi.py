"""No AMD PMF heartbeat. Loaded by tools/patch_acpi.py, which provides aml()."""

GROUPS = {
    # PMF.PMF1: M492 = M493 (60 s) -> M492 = Zero, so the OS sends no heartbeat. Function 4 is not in the
    # supported mask, only writes a debug code to port 80h, and returns nothing: Linux repeats it for ever
    # without acpi=strict and stops after the first with it.
    "heartbeat": (b"SSDT", b"CPMPMF\0\0", [
        (aml("70 'M493M492'"), aml("70 00 'M492' A3 A3 A3"), 1),
    ]),
}
