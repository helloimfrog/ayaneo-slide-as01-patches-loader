// Part of loader/acpifix.c, included there.
#include "gp18.h"

// Linux hangs when it wakes unless this port stays on (gp18.asl). Windows wakes without it, so it never gets the
// table, also not when another system was tried first. Returns 1 when the fix is missing.
#ifndef PORT  // a test build can name another device
#define PORT "GP18"
#endif
static int keep_port_on(int windows) {
    static u64 key;
    static int added;
    AcpiTable *acpi;
    const char *error = 0;
    if (windows) {
        if (added && !sys->boot->locate_protocol(&ACPI_TABLE, 0, (void **)&acpi) && !acpi->uninstall(acpi, key)) added = 0;
        INFO(); print(added ? "SSDT GP18: could not be removed, restart before using Windows\n" : "SSDT GP18: not for Windows, left out\n");
        return added;
    }
    if (!added && !(error = in_dsdt(PORT) ? add_table(AML_gp18, sizeof AML_gp18, &key) : "port not found")) added = 1;
    if (error) SKIP(); else OK();
    print("SSDT GP18: wake from sleep in Linux"); if (error) { print(": "); print(error); } print("\n");
    return error != 0;
}
