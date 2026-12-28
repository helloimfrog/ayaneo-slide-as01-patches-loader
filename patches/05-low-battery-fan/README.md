# 05: the fan fails after a low battery

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../../AGENTS.md).

The changed bytes are in [ec.py](ec.py). The built image, its SHA-256 and flashing: section 5.10 ([docs/5-ec.md](../../docs/5-ec.md)).

| Offset | Old | New | Reason |
|---|---|---|---|
| `0xA019` | `40 02` | `00 00` | do not change the PWM configuration when the battery is low |

**State.** Part of the EC image in use since 2026-12-25. The fault was not reproduced on the user's machine.

**Fan fault when the battery is at 15 % or below.** Source: [ayaneo-slide-fan-fix](https://github.com/cpmetz/ayaneo-slide-fan-fix), which uses the same EC file. Checked against the code here:

- `0x9FFC` calls `0x9FC2` when `0x1609` bit 4 = 0 (apparently AC not connected **[I]**), `0x00B0` = 1, ACPI mode is on and XDATA `0x050F` ≤ 15. `0xA05B` writes `0x180B = 0Eh`, `0x180C = 0`, while the initialization table sets `0Fh` and `02h`. No code was found that writes them back **[V]**.
- This code apparently blinks a low-battery light on pin A1 with PWM1 (`0x1853–0x1855`), but `0x180B/0x180C` are shared with the fan's PWM **[I]**. The repo above reports that the fan stops, or jumps between 0 and 100 %, until the EC is reset. Not reproduced on the user's machine.
- The patch removes this branch, so pin A1 is handled as if the battery were above 15 %. The LEDs in section 5.7 do not change. Applying only these two bytes to the vendor file gives exactly the hash that repo publishes **[V]**.
- The repo says that holding the power button for 20 seconds with the machine off resets the EC. Not verified here.
