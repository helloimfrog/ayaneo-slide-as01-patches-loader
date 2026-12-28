// Part of loader/acpifix.c, included there.
// Pin 32 of the GPIO controller is the interrupt of the touch screen. An AS01 was seen to start with it on (18043B00h).
// Windows never clears a pin that it did not enable itself, so the pin then interrupts without end and Windows stops
// with 0x133 (README.md). Bit 12 delivers the interrupt. Bit 11 stayed set after the write; that is harmless,
// the AMD driver masks a pin with bit 12 off and bit 11 on. Windows turns the pin on later.
#ifndef TOUCH_PIN  // a test build can give another address
#define TOUCH_PIN 0xFED81580
#endif
static int touch_pin_off(void) {  // returns 1 if the pin may still be on
    if (ec_state == EC_UNKNOWN) return 0;  // not an AS01
    volatile u32 *reg = (volatile u32 *)TOUCH_PIN;
    u32 old = *reg, now = old;
    if (old == 0xFFFFFFFF) { SKIP(); print("GPIO pin 32, touch screen: no answer\n"); return 1; }
    if (old & 0x1000) { *reg = old & ~0x1800u; now = *reg; }
    if (now & 0x1000) SKIP(); else OK();
    print("GPIO pin 32, touch screen: "); hex(old, 8);
    if (old & 0x1000) { print(", interrupt was on, now "); hex(now, 8); }
    print(now & 0x1000 ? ", STILL ON\n" : ", off\n");
    return (now & 0x1000) != 0;
}
