# 5. EC

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../AGENTS.md).

## 5.1 File layout **[V]**

| File offset | CODE | Contents |
|---|---|---|
| 0x00000–0x07FFF | 0x0000–0x7FFF | common area |
| 0x08000–0x0FFFF | 0x8000–0xFFFF | bank 0 |
| 0x10000–0x17FFF | 0x8000–0xFFFF | bank 1 |
| 0x18000–0x1FFFF | 0x8000–0xFFFF **[I]** | first byte `22h` (`RET`), the rest FFh **[V]**. No thunk selects bank 2. **Not empty at runtime**: the EC erases and writes `0x1B000–0x1FFFF` itself (section 5.8) |

- Common area and bank 0: file offset = CODE address. Bank 1: file offset = CODE + 0x8000.
- Cross-bank call thunks: `[0x3050, 0x361D)` (297 entries × 5 bytes, 290 to bank 0, 7 to bank 1). Keil switch table `?C?CCASE`: 0x4416. Function pointer call `?C?ICALL`: 0x443C, used for the interrupt table, the two tables 0x2A48 and 0x2CCB (apparently for the keyboard **[I]**) and the power sequences (0x3664–0x3793).
- Interrupt table: `[0x06CA, 0x084A)`, 192 big-endian 2-byte addresses, selected by XDATA `0x1110` at `0x0610–0x0627` **[V]**.
- The header `0x40–0x5F` holds an A5h sequence, configuration bytes and `ITE EC-V14.6`. Do not change it. The meaning of each byte is **[U]**, except that the EC changes byte `0x4D` from `7Fh` to `00h` itself (section 5.8).
- FFh ranges in the original file include 0x5000–0x7F7F (common area), 0xFCEE–0xFFFF (bank 0) and 0x11960–0x17FFF (file offset, bank 1). They were checked to be all FFh **[V]**; whether the EC reads them as data has not been ruled out **[U]**.
- No checksum was found at the end of the image. Whether the EC checks itself elsewhere: **[U]**.

## 5.2 Main flow

Vector 0x0000 → reset 0x0070 → init 0x00D2 → main 0x0400 → loop 0x04AB → dispatcher 0x0D88 (flags 26h.x/27h.x) → periodic tasks 0x0E9D.

**A tick of about 1 ms [I].** `0x0E9D` runs every tick; the fan task runs every 1000 ticks, `0x0FAB` every 60 of those **[V]**, apparently seconds and minutes.

**Power state, XDATA `0x00B0` [V].** `0xA069` runs every tick, checks `0x1604` bit 1 (apparently `SLP_S3#`) and `0x1609` bit 6 (apparently `SLP_S5#`) **[I]**, then writes a transition code; `0xC76B` runs a table of steps, 5 bytes each (thunk pointer, wait time, type).

| Code | When | Table | Main steps |
|---|---|---|---|
| `82h` (enter S3) | state 1 or 2, bit 1 = 0, bit 6 = 1 | `0x36EB` | clears `1606.2`, `1606.4`, `1602.1`, `1609.7`, `1604.2`; `0x163E` = `80h`; state 3 |
| `83h` (leave S3) | state 3, bit 1 = 1 | `0x372C` | sets those bits again |
| `84h` (enter S5) | both bits = 0 | `0x36A5` | |
| `81h` (to S0) | state 4 or 5, both bits = 1 | `0x361E` | |

`82h` has no debounce. If this pin went low on entering S0i3, the EC would cut power within a few ms. Windows entered deep sleep 352 times, 33.6 seconds in total, and kept running (section 4.9), so S0i3 apparently does not pull this pin low **[I]**. **Do not patch the EC on the theory that "the EC mistakes S0i3 for S3".**

From the reset vector, `0x2951` and `0xE1DC` clear XDATA `0x0000–0x0FFF` and `0x9000–0x97FF` to 0 **[V]**. Every value the host set in these two areas is lost: UMA `0x049F/0x04A0`, fan flag `0x91C8`, charge limit `0x91D1`, LED flag `0x9187`. The `FC` branch of flash mode jumps straight to 0x0400, so it does not run this clearing step.

## 5.3 Communication with the host

**ACPI EC RAM: offset `N` = XDATA `0x0400 + N`** (read 0xDD5D, write 0xDD70). After a write, `0x64` and `0x65` also call their own handlers at `0xD95A` and `0xD992` **[V]**.

**I2EC through ports 4E/4F [I]**. Offsets 87, 86, C6 and D1 show that host `0xD1xx` may map to XDATA `0x91xx`. The whole window has not been verified. The `ayaneo-platform` driver recognizes the Slide by DMI board vendor `AYANEO`, board name `AS01`. The function `ayaneo_check_charge_control` compares the first two version bytes with `00 1B` and accepts a result ≥ 0.

**Do not mix up addresses.** ACPI offset `0xD1` reaches XDATA `0x04D1`, which is not XDATA `0x91D1`. Commands `DD/DE` act on `0x009F`, which is not the UMA `0x049F`.

Sequence for one byte, following that driver (`HI` = 0xD1, `LO` = offset):

```c
outb(0x2e, 0x4e); outb(0x11, 0x4f); outb(0x2f, 0x4e); outb(HI, 0x4f);   // high address
outb(0x2e, 0x4e); outb(0x10, 0x4f); outb(0x2f, 0x4e); outb(LO, 0x4f);   // low address
outb(0x2e, 0x4e); outb(0x12, 0x4f); outb(0x2f, 0x4e);
if (write_requested) outb(val, 0x4f);
else val = inb(0x4f);
```

This sequence is not atomic. The driver holds the ACPI global lock during the access; other software must lock in the same way and must not run in parallel with the driver or AYASpace.

Sources: [ayaneo-platform](https://github.com/ShadowBlip/ayaneo-platform/blob/main/ayaneo-platform.c), [ayaneo-ec](https://github.com/torvalds/linux/blob/master/drivers/platform/x86/ayaneo-ec.c).

Commands through port 66h in normal mode. At `0x088A` the dispatcher calls `0x0A06`, then `0x088F` calls the OEM part `0xDC6C` through a thunk if the first function returns **[V]**.

| Command | Effect |
|---|---|
| 80 / 81 / 84 | read / write / query |
| 82 / 83 | burst on / off. `82` also sets bit 7 of XDATA `0x00D0` at `0xDCAE`. `83` does not clear this bit |
| 86 / 87 | ACPI mode on / off (0x00D0 bit 7) |
| A1 | read TESR (ECRAM 0x22) |
| E1 / E2 | ECRAM 0xF9 bit 0 on / off |
| **DC** | **enters flash mode. Do not send it yourself.** The only exception is `dump_ec.nsh` (section 3), when the user asks |
| DD / DE | set XDATA 0x9F = 4F / 0F (used around flashing). A normal startup already sets `4F` (`0x294E → 0x8C86`, R7 = 0) **[V]** |
| F0 | writes FFh to XDATA 0x00FC at 0x0901, purpose **[U]** |
| **FC then FD** | `FC` sets a flag, and `FD` with the flag set leads to the loop at 0xDC66 **[V]**, an EC reset **[I]** |

**After `DC` the table above no longer applies.** `0x8A74` calls `0x800C` and writes ACK `33h` at `0x8018–0x801A`. In this loop, `FC` leads back to main `0x0400`; `FE` writes registers `0x1F01/0x1F06/0x1F07` and then stops in the wait loop at `0x8124` **[V]**, apparently so that the watchdog resets the EC **[I]**. Do not send these commands yourself.

The loop at `0x801B` is a raw SPI bridge through `0x103B–0x103F` **[V]**: `01` ends the transaction and loads the flash region from XDATA `0x9F`, `02` starts a transaction, `02` and `03` both send the next byte to the flash, `04` reads a byte, `05` clears `0x103D/0x103E` to 0. **The EC does not filter opcodes**, so the software on the host decides whether it is a read or an erase. `FC` sets `0x0045 = 33h`; when `0x9000` sees this value it takes the warm start branch `0x045C` and does not clear XDATA **[V]**.

**There is a second way into flash mode [V].** The EC takes commands from another host channel through registers `0x1510/0x1511/0x1514` (function `0xFB0B`). Command `DC` on this channel calls `0xDDBC`: it answers `33h` and runs its own flash loop, which also has `FC` back to `0x0400` and an `FE` that ends in a wait loop. The host ports are apparently `68h/6Ch`, the default pair of the second PM channel on ITE chips **[I]**. Do not send any test byte to these two ports.

## 5.4 EC RAM

| Offset | Meaning |
|---|---|
| 0x00–0x02 | `00 1B 01`, initialized by function 0xF136. The function skips 0x03 and writes 0 to 0x04 |
| 0x05–0x0B | initial value `E8 07 06 1B 0B 3A 2B` (year is little-endian). See the note on 0x07 in section 4.8 |
| 0x6B | temperature used for fan control (read over SMBus 0x98) |
| 0x70 | temperature for the two secondary PWM channels |
| 0x76 / 0x77 | fan RPM, high byte / low byte |
| 0x80 | bit 0 AC present, bit 1 battery present |
| 0x88–0x89 | B1FC, full capacity (little-endian) |
| 0x8C–0x93 | 8C status, 8D–8E current, 8F–90 remaining capacity, 91–92 voltage, 93 percentage |
| 0x9F / 0xA0 | UMA size (MB) that the BIOS reads at boot (section 4.6) |

Registers 0x1E, 0x4A and 0x4B of the Linux driver `ayaneo-ec` have **no direct reference** in this EC. Do not assume they work on the Slide.

## 5.5 Fan

Flow `0x0FA2 → 0xA28A → 0xA2B4 (LJMP) → 0xA5D4`. Priority of writes to XDATA `0x1804` according to the code **[V]**. T is the EC RAM byte `0x6B`, in °C **[I]**. Use the first matching row.

| Condition | PWM |
|---|---|
| XDATA 0x91C8 = A5h | returns at once, does not write PWM |
| XDATA 0x00B0 ≠ 1 | 0 |
| ACPI mode off | 0x80 |
| T ≤ 50 °C | 0x4D (77) |
| 51–69 °C | `(9·T + 0x8B) & 0xFF`, which is 86 to 248 |
| T ≥ 70 °C | 0xFF |

- **Thermal safety.** The A5h branch also skips the high-temperature handling and the machine state. The mapping of flag `0x91C8` to host `0xD1C8` is confirmed on the real machine ([04-sleep-fan](../patches/04-sleep-fan/README.md)) **[V]**. HandheldCompanion declares `0xD1C8 = A5h` and PWM at `0x1804` for the Slide ([CEii](https://github.com/Valkirie/HandheldCompanion/blob/main/HandheldCompanion/Devices/AYANEO/AYANEODeviceCEii.cs)), and writing `0x1804` = 0 stopped the fan completely ([04-sleep-fan](../patches/04-sleep-fan/README.md)), so `0x1804` is the main fan **[V]**. Do not write `0x1804` or turn on manual mode from the host (rule 9): if the software hangs, nothing returns the fan to automatic.
- **There is no automatic return path.** `0xA5D4` is the only place that loads address `0x91C8`. No code was found that clears the flag when the host hangs; only an EC reset clears it **[V, in the code traversed]**. While the flag is A5h, the PWM keeps its last value even as the temperature rises.
- **Sensor reading.** At `0xA683` the EC clears `0x9300`, calls `0x1769`, then copies this byte to `0x046B` without checking the status at the call site. If the transaction fails and the buffer is still 0, then T = 0 and PWM = 77, so **the fan runs slowly when the sensor is lost** **[I]**. In simulations, check T = 0, 50, 51, 69, 70, 255 and both flag values.
- The address `0x1804` also appears in 5 places outside the traversed code (file offsets 0xA476, 0xA579, 0xCAD0, 0xCB6B, 0xCB8B). No instruction or pointer leading to them was found; it is not proven that this is dead code.
- 0xA57E (PWM 0x1803) and 0xA62D (PWM 0x1807) follow ECRAM 0x70; which parts they drive: **[U]**.
- `0xA28A` reads `0x181F/0x181E`, calls `0xA47D`, then writes the result high byte first at `0x0476/0x0477`. The GPIO table sets GPD6 and GPD7 (`0x162E`, `0x162F`) as inputs **[V]**, so the EC apparently cannot count the fan speed and the RPM is always 0 **[I]**.

## 5.6 Charging and bypass

Flow `0x0F8A → 0xA1A3 → 0xABCB`. At `0xAC3E–0xACA4` the EC picks the value for register `14h` according to `L = XDATA[0x91D1]` **[V]**. Host mapping `0xD1D1` **[I]**. Assume L is stable during the read.

| Value | Result |
|---|---|
| 0 or > 100 | skips both limit checks and picks the current from the machine state |
| 1–100 | picks current 0 if `XDATA[0x0493] ≥ L` or `R ≥ ((F // L) × 100) mod 65536`. If both are false, picks the current from the machine state |

- R and F are big-endian u16 values at XDATA `0x0512` and `0x0514`. Functions `0xB8C1` and `0xB867` copy them to B1RC and B1FC. B1RC may be adjusted further. At `0xAC6D` it calls integer division `0x436A`, multiplies by 100 with `0x4358` keeping the low 16 bits, then compares unsigned at `0xBB6A` **[V]**.
- `ayaneo-platform` uses `01h` to turn bypass on and `65h` (101) to turn it off. With L = 1, a percentage ≥ 1 always picks current 0. At 0% it also depends on the second comparison. It is not proven that the chip physically disconnects the battery, that the measured current is really 0, or that every limit works as the intended percentage **[U]**.

- **The second check has an arithmetic fault.** `(F // L) × 100` overflows 16 bits when `F // L ≥ 656`, so a small L can stop charging too early. F = 0 (battery data lost) also always picks current 0. For an L that does not overflow and is below 100, this check is almost never true; the effective limit is the percentage at `0x0493`.
- There is no hysteresis: when the battery drops 1 % below L, it charges again. An EC reset sets L to 0, which removes the limit.

Raw values for SMBus `0x12` **[V]**: `15h = 13200`, `14h = 0` or `1100/2500`, `3Fh = 3250/5000` (for `0x00B0 = 1` / not 1, in that order). They are read as voltage in mV, charge current in mA and input limit in mA **[I]**. The EC also writes `12h = 645Eh`, `38h = 0304h`, and reads `FEh`, `FFh` into XDATA `0x05D8–0x05DB`. No code comparing these two IDs was found.

The address `12h` and the register set `12/14/15/38/3F/FE/FF` match the [TI BQ24780S](https://www.ti.com/document-viewer/BQ24780S/datasheet/detailed-description) **[I]**. Confirm with the marking on the chip, or with `FEh = 0040h` and `FFh = 0030h`. If it is this chip:

- The steps are 64 mA for charge current, 16 mV for voltage and 128 mA for input current, assuming a 10 mΩ sense resistor. The real resistor on the board is **[U]**, so the real current may differ.
- `645Eh` sets a 175 s watchdog. If the EC stops writing `14h`/`15h` for longer than that, the chip stops charging. A modified EC must not skip these writes or turn off the watchdog.
- `38h = 0304h` is the default `0384h` with the current limit through the ILIM pin turned off. The charge current is then decided only by registers.

> **Warning:** do not raise the charge voltage or current without the datasheets of the battery cell and the charger chip. An overcharged lithium battery can catch fire.

## 5.7 LED

Function 0xB018. When XDATA `0x9187 == 0xA5` (host 0xD187 **[I]**), the EC leaves automatic mode and only follows the host's requests. There are four groups, each with 22 bytes (registers `00h–15h`) and a trigger byte. Write 1 to start; the EC clears it to 0 when done **[V]**:

| Data (XDATA) | Trigger byte | Function | Direction | Used by the Linux driver |
|---|---|---|---|---|
| 0x9150–0x9165 | 0x9166 | 0xB51C | reads from the LED chip into XDATA | no |
| 0x9170–0x9185 | 0x9186 | 0xB54E | writes to the LED chip | right LEDs |
| 0x9190–0x91A5 | 0x91A6 | 0xB580 | reads from the LED chip into XDATA | no |
| 0x91B0–0x91C5 | 0x91C6 | 0xB5B2 | writes to the LED chip | left LEDs |

Each time a write group is triggered, the EC sends registers `02h–15h`, including bytes the host has not set (0 after an EC reset) **[V]**.

In automatic mode, the LEDs follow AC power and the battery level (thresholds 16 % and 97 %). They go out only when `0x00B0` ≠ 1, which does not happen in Modern Standby; [09-sleep-lights](../patches/09-sleep-lights/README.md) turns them off there.

## 5.8 The EC writes its own flash

The three paths below run in the original firmware, without `ifu`. The 8051 code of all three was read. `0xEB38` and `0xDF8C` were also compared with Ghidra's output; the startup path was not.

| Path | Trigger | Effect |
|---|---|---|
| At startup, `0x0426–0x043F` | flash byte `0x4D` is nonzero (`7Fh` in the vendor file) | writes `00h` to address `40 00 4D` **[V]**, which is file offset 0x4D **[V, dump]**. Written only once after each flash: when the byte is already `00h`, `0x0432` skips it **[V]** |
| Crash dump, `0xEB38` | XDATA `0x9564` is nonzero, set at `0xA104` | erases 20 blocks × 0x400 from `0x1B000` to the end of `0x1FFFF`, then writes data at `0x1B000` and `0x1D000` and a `CRA:` header at `0x1FE00` **[V]**. Apparently an AMD CPU error log **[I]** |
| Mailbox, `0xDF8C` | XDATA `0x96F0`, checked in every main loop (`0xA2DC`) | `DDh` erases the sector at address `0x96F2:0x96F3:0x96F4`. `EEh` reads flash into XDATA **[V]** |

> **Warning:** the mailbox does not check the address. After an EC reset the three address bytes are 0, so writing just `DDh` to `0x96F0` makes the EC erase the sector with the reset vector. The mapping to host `0xD6F0` is **[I]**. This is the reason for rule 9.

- Do not place patch code in `0x1B000–0x1FFFF`.
- Crash dump condition at `0xA0F3–0xA108` **[V]**: XDATA `0x9554` has both bit 1 and bit 2 set, and `0x956C` is 0. Then `0xEB38` runs a state machine in `0x9564`, starting from `1` (erase the region). What sets the two bits of `0x9554`: **[U]**. Leads: two pieces of code that `check` does not reach are `0xE418–0xE494` (writes `0x9550`, `0x9552`, `0x9553`, not `0x9554`) and `0x9EFF` (reads `0x9564`, `0x956C`, `0x956D`) **[V]**.
- Path that writes byte `0x4D` **[V]**: `0x8C35` reads the byte through `0x103B–0x103F` with `0x103E = 40h`. `0x8C50` calls `0x8A8C` (opcode `06`), `0x8B9A` (opcode `02`, address from XDATA `0x0095–0x0097`, data from `0x0A00`), then `0x8B23` (opcode `04`). It does not erase the sector, so it can only change 1 bits to 0.
- When comparing a dump with the vendor file, treat 0x4D and `0x1B000–0x1FFFF` separately. A difference anywhere else must be explained before the dump is used.
- The flash write functions (`0x8162–0x8C34`) are moved to RAM by `0xE1ED` to run, with addresses fixed in the call. Moving them would break flash writing **[I]**.

## 5.9 EC dump from a real machine **[V, dump]**

Read on 2026-12-23 with `dump_ec.nsh`, twice, 131072 bytes each, same SHA-256:

`a2a67cb698a17a9f75ae88e483ecce00488da3b70dc99ffe51cbb78627ec8887`

- **It differs from the vendor file in exactly one byte:** `0x4D`, `7Fh` to `00h`. Changing this byte in a copy of the vendor file gives exactly the hash above. The machine's EC runs the vendor's version and was not modified.
- `0x4D = 00h` matches the startup write path in section 5.8. The EC apparently wrote this byte itself on the first startup after flashing **[I]**.
- `0x1B000–0x1FFFF` is all FFh: there is no `CRA:` record. The EC has apparently saved no crash dump since it was last flashed **[I]**.
- This EC dump contains no serial number or private data of the machine, unlike a BIOS dump.
- The two files were written 16 seconds apart, including the wait for a key press. One read takes no more than 16 seconds.

**How to use it.** If another machine's EC dump gives exactly the hash above, it does not need to be analyzed again. Use the **vendor file** as the base for patching and for reflashing, and keep `7Fh` at `0x4D`; the EC changes it by itself. After flashing a modified version and starting it, a new dump should differ from the flashed file only at `0x4D`, and in `0x1B000–0x1FFFF` if there is a crash dump.

## 5.10 Modified EC image (flashed on a real machine)

The image is built from the vendor file with [build_ec.py](../tools/build_ec.py). The EC does not depend on the RAM version. Versions 1 to 5 are no longer used; they are in the git history (version 5: commit `8425248`).

| Version | Contents | SHA-256 | Status |
|---|---|---|---|
| 6 | while the sleep flag is set, the fan is off, whatever the manual flag `0x91C8`; if the chip reaches 90 degrees, the fan runs at full speed until it is below 75; the EC clears the flag itself when the machine powers off or restarts; restores the fan speed on wake; low-battery fix | `de17526efafd9d4ab6113d0cc7e30bfb44a68fba472ba9f181c643de1b1add5e` (16-bit sum `0xDFCA`) | **version in use.** Flashed on the real machine 2026-12-25, it powered on normally. 3 minutes of sleep: the fan stopped and the temperature did not jump (user report) |

The changed bytes, how they work and what was tested: [04-sleep-fan](../patches/04-sleep-fan/README.md) (fan off in sleep) and [05-low-battery-fan](../patches/05-low-battery-fan/README.md). `build_ec.py` puts every `patches/*/ec.py` into the image, so a new one makes a new EC version.

**Flashing:**

- Item `C` accepts only the stock EC; item `B` accepts only version 6. Any other EC, version 5 included, is refused. The loader only reads `0x04B9`. No use of this byte was found in the original EC code or the DSDT.
- **Risk of losing the machine:** no way to recover the EC from outside is known (section 8). On 2026-12-24 the user read this warning and asked for an EC flashing item on the USB.
- After flashing: dump again; it may differ from the flashed file only at `0x4D` and `0x1B000–0x1FFFF`.
