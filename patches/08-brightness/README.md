# 08: lowest and highest brightness look the same

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../../AGENTS.md).

**Fault.** `ATIF` function `10h` tells the AMD driver to keep the backlight between 38 and 218 of 255.

**Patch** ([acpi.py](acpi.py), groups `backlight` and `backlight-linux`). SSDT `CDFAAIG2` `0x1AC9`, 56 bytes: the debug print `M460 ("... Min Input Signal Level ...")` in `AF16` becomes `ATIB = Buffer (0x100) {...}` with our own table and 16 `Noop`. The loader uses `backlight` for Windows and `backlight-linux` for any other system ([loader.h](loader.h)). The values are `BACKLIGHT_WINDOWS` and `BACKLIGHT_LINUX` in `acpi.py`. Offsets count within each table of the ROM.

**State.** This version has been tried on the real machine (user report, 2026-12-28). Which systems, and how each level looks, was not recorded.

**The lowest and highest screen brightness look almost the same, on both Windows and Linux (user report, 2026-12-28).**

- Cause: `AF16` copies its answer from table `$A80` in `AmdCpmOemInitPeim` (TE file offset `0x42B8`, data at `+0xD4`): `19 00 00 00 00 50 32 26 DA 06`, then 6 curve points. That is default 80 % on AC and 50 % on battery, lowest level `26h` = 38, highest `DAh` = 218 **[V]**. It looks like AMD sample data that was never adjusted for this panel **[I]**.
- The table in use is `CDFAAIG2`, in all five Windows reports and in the Linux log **[V, dump]**. Both the Windows driver **[I]** and Linux (`Using custom brightness curve` **[V, real-machine log]**) use its lowest level and its curve.
- **Seen on the real machine in Windows [user report, 2026-12-28]:** level 12 is not dark enough as the lowest setting, 3 is too dark, 6 is right. Levels 65 and 218 look almost the same although the PWM differs 3.3 times, so the panel apparently gets hardly brighter above about 65 **[I]**. This also explains the stock fault, because the vendor's range starts at 38. Nobody has measured the light; a light meter reading at a few levels would settle it. It is the same on AC and on battery.
- **Current levels:** each 10 % of the slider multiplies the level by 1.33, from 6 at 0 % to 78 at 90 %; the last 10 % goes up to 218. Levels at 0, 10, ... 100 %: 6, 8, 11, 14, 19, 25, 33, 44, 59, 78, 218.
- **The two drivers read the points differently, so each system gets its own table.** AMD's power module (`modules/power/power.c`, `initialize_backlight_caps`) takes a point as "slider percentage → level" and interpolates. Its commit `4cef2ac4c795` says that "Other OS supported by DC" uses this module, apparently Windows **[I]**; the Linux kernel has the file since 7.2. Linux 7.0 (`convert_custom_brightness`) computes `level × percentage(level) / 101`, keeps the last percentage above the last point, and adds the lowest level twice **[V, code read]**. The Linux table has lowest level 3 for that reason, and gives the same light as the Windows table **[V, driver code recalculated; not measured]**.
- The power module ignores the curve unless the percentages rise from 1 to 99 and the levels rise strictly between lowest and highest **[V, code read]**. The Linux table breaks this rule on purpose (last signal 255), so a newer Linux with that module falls back to AMD's own quadratic curve from 3 to 218 instead of misreading it. `test_backlight_range` checks both tables.
- The loader patches once per power-on, so if one system fails to load and the user then opens one of the other kind, it keeps the first one's curve: usable, only less even. The choice between the two tables was tested with the real loader file **[V, QEMU]**.
- 218 was left alone: the reason for the vendor's limit is **[U]**. The vendor's release note mentions a fixed flicker at low brightness, and 38 may be part of that fix **[I]**. If the screen flickers at the lowest setting, raise the lowest level in both tables. AMD's driver sets a floor of 1 % (`0x28F`, level 2.6) for its own dimming **[V, code read]**.
- `LCD._BCL` in the DSDT lists only 10 to 80 %, but the sleepstudy reports show time spent at 0–4 % **[V, dump]**, so Windows apparently does not use ACPI `_BCM` **[I]**, and `_BCL` was not changed.
- Check on Linux: `cat /sys/class/backlight/amdgpu_bl1/max_brightness` should be 55255 with the patch and 46260 without. These numbers are calculated.
