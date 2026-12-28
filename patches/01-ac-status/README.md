# 01: battery % missing while charging

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../../AGENTS.md).

**Fault.** `\_SB.ACAD._PSR` is empty but the device is still enabled; `EC0.ADP1` has a correct `_PSR` but its `_STA` returns 0 **[V]**. Windows loses the battery % while charging unless Microsoft AC Adapter is disabled.

**Patch** ([acpi.py](acpi.py), group `ac`). DSDT `0x7DFF`: `0F`→`00`. `0x82C6`: `_STA`→`XSTA`. Four `Notify` calls at `0x7FF5`, `0x800A`, `0x84EE`, `0x8537`: `ACAD`→`ADP1`. The name `ACAD` stays because `_WAK` writes `ACAD.ACDC`.

Offsets count within each table of the ROM. The empty `ACAD._PSR` also changes what Linux sees, see [06-linux-heartbeat](../06-linux-heartbeat/README.md).

**State.** Works on the real 32G machine (user confirmed 2026-12-23).
