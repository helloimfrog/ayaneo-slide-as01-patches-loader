// Part of loader/acpifix.c, included there.
// The fix of acpi.py would double every press in S3 mode (fixed power button). Returns why it must be left out, or 0.
static const char *button_error(int group, const u8 *fadt) {
    return same(GROUPS[group].name, "button", 6) && (get(fadt + 112, 4) & 0x200010) != 0x200010 ? "Modern Standby is off" : 0;
}
