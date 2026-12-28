# 9. Open items

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../AGENTS.md).

- Brightness: whether the current levels look right in Windows and on Linux, whether level 6 flickers, and how much light the panel gives at each level ([08-brightness](../patches/08-brightness/README.md)).
- Stick lights in sleep: whether they go out and come back in Windows, with and without AYASpace, and what turns them off on Linux ([09-sleep-lights](../patches/09-sleep-lights/README.md)).
- Linux: whether removing `acpi=strict` with group `heartbeat` stops the unexpected restarts ([06-linux-heartbeat](../patches/06-linux-heartbeat/README.md)).
- 0x133: boot about 10 times through a loader with `touch_pin_off` and Goodix enabled; who writes `18043B00` to pin 32 ([02-touch-bluescreen](../patches/02-touch-bluescreen/README.md)).
- The loader on the real machine: item `D` with the F7 menu, which install script put a loader on the internal drive and whether it ran correctly; what wakes the CPU during sleep (section 4.9).
- PSB fuse state, model and voltage of the SPI chip, exact ID of the EC chip (needs the real machine). The `/S` branch of `ifu` prints a line `SPIDeviceID=` (function `0x2C74`) **[V]**; take a photo of the screen while dumping to get this ID. It is the ID of the flash, and may not lead to the EC chip ID **[I]**.
- Whether ROM Armor is on.
- Which BIOS menus really appear on the machine (needs photos of the tabs).
- Whether the fan, charging and keyboard work normally after an EC dump (`FC` branch) without powering off.
- What sets bits 1 and 2 of XDATA `0x9554` to trigger the EC crash dump (leads in section 5.8).
- When the machine rewrites the APCB and APOB; the meaning of the `GNBG` group and PSP soft fuse `0xC141`.
- Which software writes EC RAM 0x9F/0xA0. Whether a restart, a shutdown or sleep resets the EC.
- The host's I2EC mapping for the whole range `0x90xx–0x97xx`, and which software uses the mailbox `0x96F0`.
- The sensor value when an SMBus transaction fails, and the loads on PWM 0x1803 and 0x1807.
- Confirming the BQ24780S charger and the current sense resistor, bypass behavior at 0% battery, the meaning of APCB token `0xB331378E`.
- The handler tables for the buttons and the slide-out keyboard in the EC.
