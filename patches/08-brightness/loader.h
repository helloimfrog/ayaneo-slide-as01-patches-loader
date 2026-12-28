// Part of loader/acpifix.c, included there.
// The two drivers read the points of the brightness curve differently, so acpi.py has one group for Windows and one
// for any other system. Returns 1 for the group that this system must not get.
static int wrong_backlight(int group, int windows) {
    return windows ? same(GROUPS[group].name, "backlight-linux", 16) : same(GROUPS[group].name, "backlight", 10);
}
