# 09: the stick lights stay on in sleep

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../../AGENTS.md).

**Patch.** [uple.asl](uple.asl) is a new ACPI table with the method `UPLE`. `UPHK` in [uphk.asl](../04-sleep-fan/uphk.asl) calls it, because Windows and Linux report sleep only to `UPHK` and only one table can define that. [loader.h](loader.h) adds the table and cleans up after a crash. Nothing in the EC image changes for this fix, but it works only together with fix 04, so the loader adds the table only when it recognizes the modified EC. Fix 04 works without this table **[V, acpiexec]**.

**State.** Not tried on the real machine yet. Reported by the user on 2026-12-28: the lights go out in sleep on Linux, but not in Windows.

**Why they stay on:**

- **The EC does not know that the machine sleeps [V].** The LED task `0xB018` sets every colour to 0 (`0xB490`) only when XDATA `0x00B0` ≠ 1. In Modern Standby that byte stays 1, the same cause as [04-sleep-fan](../04-sleep-fan/README.md). When software holds the lights (`0x9187` = A5h), the EC does not check the power state at all.
- **Software in Windows:** HandheldCompanion's classes for the Slide have no code for sleep **[V, code read]**; the rest of that program and AYASpace were not read **[U]**.
- **Why they go out on Linux: [U].** The driver `ayaneo-platform` can do it, but only when its `suspend_mode` is `off`; its default `oem` gives the lights back to the EC, which keeps them on **[V, code read]**. To see it: `cat /sys/class/leds/*/suspend_mode`.

**How the fix works.** On notification 7 or 5 the lights go out, on 8 or 4 they come back. Only the first call of each kind does something; a second one would save the dark state as the state to go back to. The bytes are written through ports 4E/4F (section 5.3) while holding the ACPI global lock. All of them are allowed by rule 9.

| Lights held by | Going out | Coming back |
|---|---|---|
| the EC (`0x9187` ≠ A5h) | `0x9187` = A5h, registers `02h–15h` as the EC sets them but with every colour 0, trigger both chips | `0x9187` = 0, the EC sets the colours again |
| software (`0x9187` = A5h) | save register `02h` of both chips, set it to `31h`, trigger | write the saved values, trigger. The EC sends the software's own colours again |

- **Do not use `31h` in the first case.** At 15 % battery or below, `0xB3F7` does not write registers `02h` and `10h–14h`, so the low-battery light would stay dark after wake **[V, 8051 simulation]**.
- `31h` is the value that `ayaneo-platform` uses for off on the Slide **[V, code read]**. That it makes the lights dark was not checked separately **[I]**.
- **A crash in sleep** leaves `0x9187` = A5h, so the lights would stay dark until the EC resets. The loader writes 0 to it whenever it adds the table. After booting directly with F7 nothing does that. If software held the lights before the crash, register `02h` stays `31h` until the battery is above 15 % or the charger is in.

**Checked.** The tests take the port writes of the real table from `acpiexec` and run them through the vendor's LED task on a model of the two LED chips: dark in sleep, and the same registers as without sleep afterwards, for every change of charger and battery level while asleep **[V, 8051 simulation]**. The two tables also load and run with the real DSDT **[V]**, and the loader adds both **[V, QEMU]**. No table in the ROM uses ports 4E/4F **[V]**. They are not in ACPICA's list of ports that ACPI code may not use (`hwvalid.c`), which follows the list of Windows **[V, code read]**.

**Known limits:**

- The charging light is off in sleep too. The vendor's EC does the same in S3 and when the machine is off **[V, code read]**.
- Programs in Windows use ports 4E/4F without the global lock. If one does so in the same moment, a byte can go to a wrong address. The table needs the ports for a few milliseconds at most **[I]**, twice per sleep.
- If software switches the lights on after notification 7, they are on during sleep, because only the first call turns them off. Waking up then brings back the on/off state from before.
- After sleep in the EC case, the dark values stay in the write buffers (`0x9172–0x9185`, `0x91B2–0x91C5`). Software that starts later and does not set registers `0Fh–15h` itself sends these values.

**Alternative, not built:** let the EC itself jump from `0xB018` to `0xB490` while the sleep flag is set. This avoids ports 4E/4F, but needs a new EC version and a flash.
