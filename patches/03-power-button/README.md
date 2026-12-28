# 03: the power button does not wake the machine

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../../AGENTS.md).

**Fault.** `GPIO._EVT(0)` only notifies `PWRB` when bit 0 of EC RAM `0xCC` is 1, but no EC code was found that refers to `0x04CC` **[V]**.

**Patch** ([acpi.py](acpi.py), group `button`). SSDT `CPMGPIO0` `0x86D`: `7B`→`7D`. Applied only when the FADT flags have both bit 4 and bit 21, to avoid a double press in S3 mode.

Offsets count within each table of the ROM.

**State.** One press woke the machine (sleepstudy, 2026-12-24), not yet repeated many times.
