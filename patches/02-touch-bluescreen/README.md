# 02: blue screen 0x133 at startup

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../../AGENTS.md).

**Fault.** `I2CA.TCS1.INTI` writes `0x10041A00` to GPIO register `0x20`, turning on the two interrupt bits `0x1800` that belong to the GPIO driver **[V]**.

**Patch** ([acpi.py](acpi.py), group `touch`). DSDT `[0x75F9, 0x76FF)`: `INTI`/`INTO` leave those two bits as they are. The space comes from `ASEL`, a method that nothing calls.

Offsets count within each table of the ROM. The second part is [loader.h](loader.h): `touch_pin_off` turns off the pin 32 interrupt just before the operating system starts.

**State.** Group `touch` alone is not enough: 0x133 came back on 2026-12-25 at power-on after a full shutdown, so the loader now also turns off the pin 32 interrupt; that has run once on the real machine and still needs many more boots.

**Blue screen 0x133 at startup [V, dumps from one machine].** Five minidumps (two on 2026-12-15, then 2026-12-23, 2026-12-24 19:20, 2026-12-25 15:27) all have parameter 1 = 1, crashed 124–126 seconds after power-on, and have the same `amdgpio2.sys` `2.2.0.137` and `msgpioclx.sys`. Disabling the device `GDIX1002` stops the crash.

Sequence of events:

1. Pin 32 already has both interrupt enable bits `0x1800` set in hardware while Windows has not enabled it. Dump of 2026-12-25: list of firing pins = `0x100000000` (bit 32), list of pins Windows enabled = `0x6C4000000106080D`, exactly the 12 pins of `_AEI`, without 32 **[V, dump]**.
2. `AMDGpioQueryActiveInterrupts` (`0x2A41`) `AND`s the two lists and gets 0, so nobody clears the interrupt **[V]**. It keeps firing until Windows enables pin 32.
3. `GoodixTouchDriver` starts, and `msgpioclx` is about to send the request to enable the pin. The sending function (`0x2DFE0`) is in pageable code and crosses the page boundary `0x2E000`. All five dumps stopped at a read fault on this page: error code `10h`, address `msgpioclx+0x2E000` **[V, dump]**.
4. Reading the page needs the disk, but the CPU is busy with the interrupt, so it never finishes and Windows stops after 120 seconds **[I]**. If the page is already in RAM, the pin is enabled at once and the machine runs normally **[I]**. That is why the crash comes and goes, and a few good boots prove nothing.

- **The `touch` patch** only stops `INTI` from setting `0x1800` itself; the patched `INTI`/`INTO` **keep** the two bits as found. `amdgpio2` and `msgpioclx` do not clear unknown pins at startup **[V]**.
- **Pin 32 is already enabled before Windows runs [V, photo of the real machine, 2026-12-25].** The loader read `0xFED81580` = `18043B00` just before opening Windows, and group `touch` had been patched that time. This value means a level interrupt, active low, currently asserted, with bits 11, 12 and 13 all set. It was not written by `INTI` (`10041A00`), nor by `amdgpio2`, because that driver also sets bit 5 for active-low pins **[V]**.
- **Who writes that value: [U].** It is not the BIOS pin table: `$A10` in `AmdCpmOemInitPeim` sets pin 32 = `0x882`, and the function that sets pins (`0x5142` of `AmdCpmInitPeim`) only writes byte 2 and the mux; no module contains the fixed address `0xFED81580` **[V, code read]**. What remains is the chip's default value, the PSP firmware, or code that computes the address at runtime. It apparently happens on every boot **[I]**, but it was measured only once.
- **The fix in the loader (`touch_pin_off`).** Just before opening the operating system, if bit 12 is on, it writes back the value it read `& 0xFFFFE7FF`, the same operation `amdgpio2` uses to turn a pin off (`0x17B7`) **[V]**. On the real machine the value read back was `18042B00`: bit 12 off, bit 11 still on **[V, photo of the real machine]**. That is enough: the interrupt mask function of `amdgpio2` (`0x24FA`) also clears bit 12 and **sets** bit 11 **[V]**. It touches only pin 32, only when it recognizes the AS01 EC, and it needs group `touch` patched, otherwise `INTI` turns the pin on again. There have not been enough boots to conclude that 0x133 is gone.
- Booting directly with F7 does not get this fix. Neither would a modified ROM.
- On another 0x133, first check whether the stack goes through `msgpioclx` and `amdgpio2`: 0x133 is a general code and other drivers can cause it too.
