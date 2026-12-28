# 04: the fan keeps running in sleep

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../../AGENTS.md).

Two parts that only work together: [ec.py](ec.py) changes the EC, and [uphk.asl](uphk.asl) is a new ACPI table that tells the EC when the OS sleeps. It also calls the table of [09-sleep-lights](../09-sleep-lights/README.md), if that is loaded. The loader adds the table only when it recognizes the modified EC, and shows its counters as `Last standby` ([loader.h](loader.h)).

The changed bytes are in [ec.py](ec.py). The built image, its SHA-256 and flashing: section 5.10 ([docs/5-ec.md](../../docs/5-ec.md)).

| Offset | Old | New | Reason |
|---|---|---|---|
| `0xA2B4` | `02 A5 D4` | `02 FC EE` | the fan task jumps to the new code first, then to the original fan function, so the `0x91C8` check of that function cannot block the new code |
| `[0xFCEE, 0xFD4D)` | FFh | 95 bytes | 87 bytes that handle the fan during sleep, 8 bytes at `0xFD45` that clear the flag |
| `0xC464` | `12 FB 7C` | `12 FD 45` | clears the flag, then calls `0xFB7C` as before |

**State.** In use on the real machine since 2026-12-25. 3 minutes of sleep: the fan stopped and the temperature did not jump (user report).

**Why the stock machine fails:**

- **ACPI does not tell the EC about sleep [V].** `UPEP` calls `EC0.UPHK`, but no table defines that method. The EC leaves `0x00B0 = 1` at `0xC99A` when bit 1 of register `0x1604` is 0 (bit 6 of `0x1609` is checked too), apparently `SLP_S3#` and `SLP_S5#` **[I]**. Whether that pin goes low in S0i3 on this board: **[U]**, apparently not (section 5.2).

**How the sleep flag works:**

- The flag is EC RAM `0xB0` = `5Ah`, set by `UPHK` on notification 7 (entering standby, after 3, which is screen off) or 5 (entering low power), and cleared on 4 or 8. Notification 6 leaves it alone. Both 5 and 7 are needed: Windows apparently does not send 5 while a device is busy **[I]**. No `MOV DPTR` to `0x04B0–0x04B8` was found, and the DSDT does not declare these bytes **[V]**. Whether other software uses them: **[U]**.
- Windows does call `UPHK` on the real machine **[V, photo of the real machine]**. `_DSM` with Microsoft's UUID returns mask `F9 01`, so it includes notification 4 **[V]**. It is not known whether Windows really calls 4 on the machine, so 4 alone is not used to clear the flag.
- **The EC clears the flag itself** when `0x00B0` is not 1, and in `0xC462`. That function also clears ACPI mode (`0x00D0` bit 7) and runs from `0x0DB1` when `0x00F5` goes 1 → 2 → 3 at `0x0595–0x05B2` **[V]**, apparently the host's reset pulse **[I]**. Purpose: if Windows hangs during sleep, the fan is not left off in the next session.
- `Last standby` in the loader shows the counters, `flag at wake` (90 is correct, 0 means the EC cleared the flag partway) and `asleep` (seconds from the last notification 7 to 8, at most 255). If `asleep` is much shorter than the real time, 8 arrived early. `highest` is only sampled on notifications, so the real peak may be higher.
- **Division of work (user request 2026-12-25):** all fan faults are fixed in the EC, not patched by the loader. The loader only tells the EC that the OS is sleeping, because the original ACPI tables do not.
- **Linux and `UPHK`:** according to `drivers/acpi/x86/s2idle.c`, Linux calls `_DSM` with revision 0. The DSDT returns mask `03h` for AMD's UUID, so only Microsoft's UUID is used: sleep is 3, 7, 5; wake is 6, 8, 4 **[V, code read]**. `acpiexec` gives the right result **[V]**.

**What the EC does while the flag is set:**

- Every run of the fan task sets `0x1804` = 0. The old speed is kept in XDATA `0x04B9` and written back once on wake, because the original function does not touch the PWM in manual mode.
- **Emergency level** (user agreed 2026-12-25). Version 5 had none: with FurMark still running and `dam` disabled, the chip was at 112 degrees at wake after 173 seconds **[V, user read from the screen]**. When `0x046B` is 90 or more it sets `0x1804` = `FFh` and holds it until below 75. It writes `0x1804` directly and does not call the original function, because that function exits at once when `0x91C8` = A5h. The "emergency running" state is `0x1804` ≠ 0 and `0x04B9` ≠ 0, so no new byte is needed. The levels 90 and 75 (`HOT`, `COOL`) were our choice. It has only been checked in simulation; it is not known whether it has ever run on the real machine.
- If the chip is at 75–89 degrees when sleep starts, the fan still stops at once: the user does not want to wait for it to cool, so **do not add a lower limit on your own**. Version 3, which stopped the fan only below 60 degrees, did not stop it in real sleep, although the measured temperature was below 60; the cause is **[U]**.
- If the sensor fails and returns 0, there is no protection: the fan stays off. `0xA683` reads SMBus `0x98`, command `01h` **[V]**, which matches the SB-TSI sensor in AMD APUs, meaning the die temperature; it may not answer while the chip is in deep sleep **[I]**. The temperature task runs more often than the fan task; the fan task apparently runs about once per second **[I]**.
- PWM `0x1803` and `0x1807` are unchanged. With the flag off, the three fan functions give the same result as the vendor version at every simulated temperature **[V, 8051 simulation]**. `0xA6B4` stays as in the vendor version, because the three PWM functions and `0xA51B` in the code not traversed all call it **[V]**.
- **PWM `0x1804` = 0 stops the fan completely [V, user confirmed on the real machine, 2026-12-24].** `0xD1C8 = A5h` and `0x1804 = 0` were read back through I2EC, so the host mapping of these two bytes is correct. The GPIO table at `0x2B27` sets pins A2 and A5 to their alternate function and A1 to output **[V]**, so `0x1804` and `0x1807` apparently both reach real pins, and `0x1803` does not **[I]**.
