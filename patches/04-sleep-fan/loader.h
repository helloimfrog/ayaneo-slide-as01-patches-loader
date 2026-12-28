// Part of loader/acpifix.c, included there.
#include "uphk.h"

// Adds uphk.asl. Returns 1 when the fix is missing.
static int add_sleep_hook(void) {
    static u64 key;
    if (ec_state != EC_MODDED) { INFO(); print("SSDT UPHK: fan off in sleep needs the modified EC, left out\n"); return 0; }
    // A BIOS image with these fixes built in has this method in its DSDT (docs/4.9-loader.md). Never define it twice.
    const char *error = in_dsdt("UPHK") ? "already in this BIOS" : add_table(AML_uphk, sizeof AML_uphk, &key);
    if (error) SKIP(); else OK();
    print("SSDT UPHK: fan off in sleep, "); number(sizeof AML_uphk); print(" bytes"); if (error) { print(": "); print(error); } print("\n");
    return error != 0;
}

static void show_last_standby(void) {  // the counters of uphk.asl
    static const char *const LABEL[] = {"flag ", ", screen off ", ", standby ", ", low power ",
                                        ", wake ", ", at wake ", " C, flag at wake ", ", highest ", " C, asleep "};
    int v[9], sum = 0;
    for (int i = 0; i < 9; i++) sum |= v[i] = ec_read((u8)(FLAG + i));
    if (sum <= 0) return;
    INFO(); print("Last standby: ");
    for (int i = 0; i < 9; i++) { print(LABEL[i]); number((u32)v[i]); }
    print(" s\n");
}
