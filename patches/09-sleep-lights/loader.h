// Part of loader/acpifix.c, included there.
#include "uple.h"

// Adds uple.asl. Returns 1 when the fix is missing.
static int add_sleep_lights(void) {
    static u64 key;
    if (ec_state != EC_MODDED) { INFO(); print("SSDT UPLE: lights off in sleep needs the modified EC, left out\n"); return 0; }
    const char *error = add_table(AML_uple, sizeof AML_uple, &key);
    // XDATA 9187: A5h means that software holds the lights. uple.asl does that in standby, so after a crash there they
    // would stay dark until the EC resets. No such software runs yet, so give them back to the EC.
    if (error) SKIP(); else { OK(); ec_xdata(0x87, 0); }
    print("SSDT UPLE: lights off in sleep, "); number(sizeof AML_uple); print(" bytes"); if (error) { print(": "); print(error); } print("\n");
    return error != 0;
}
