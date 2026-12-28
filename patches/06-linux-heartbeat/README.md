# 06: Linux restarts by itself

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../../AGENTS.md).

**Fault.** `PMF.PMF1` reports a heartbeat period of 60 seconds, but `APMF` function 4 returns no value. Linux calls it forever without `acpi=strict`.

**Patch** ([acpi.py](acpi.py), group `heartbeat`). SSDT `CPMPMF` `0x85D`, 9 bytes: `M492 = M493` becomes `M492 = Zero` and three `Noop`.

Offsets count within each table of the ROM.

**State.** Active in the Linux log of 2026-12-28. The machine was then left on for a long time and did not restart (user report, 2026-12-28). How long, and whether `acpi=strict` was removed for this, was not recorded, so it is not proven yet that this patch stops the restarts.

**Linux restarts by itself without `acpi=strict`.** Many Slide users report this, and say `acpi=strict` fixes it ([ChimeraOS #892](https://github.com/ChimeraOS/chimeraos/issues/892)). The user of this machine reports the same (2026-12-25).

- `acpi=strict` only turns off ACPICA's slack mode and changes a few checks in `pci_link.c` **[V, kernel 7.4 code read]**. In slack mode, a method without `Return` still returns 0 or the last value.
- All 28 tables of the machine were reviewed; only two differences have an effect while Linux is running:
  1. `ACAD._PSR` is empty: slack always reports no AC power, strict keeps the driver from loading. Group `ac` ([01-ac-status](../01-ac-status/README.md)) fixes it.
  2. **The AMD PMF heartbeat.** Table `$AE0` in `AmdCpmPmfBoardPeim` (TE `0x18B0`) has function mask `0x42C3` and period `3Ch` = 60 seconds **[V]**. The mask does not include function 4, but `amd_pmf` only checks for a nonzero period. On each call, `APX4` writes `D6040000h + n` to port `0x80`. Slack: the driver gets a value and schedules the next call, forever. Strict: there is no value, so it stops after the first call **[V, `acpiexec` with the machine's tables, and driver code read]**.
- **It is not proven that the heartbeat causes the restarts [I].** No EC code or SMM trap was found that reacts to port `0x80`; the only trap that was read is `0x2EB`. The code `0x00080800` recorded by the community also appears after a normal restart, so it says nothing about the cause.
- Group `heartbeat` sets the period to 0, so the driver sends no heartbeat. All `APX*` functions only write debug codes to port `0x80` **[V]**, so no feature is lost. The loader patched the machine's tables correctly in QEMU **[V, QEMU]** and on the real machine (`heartbeat fix: active`, 2026-12-28) **[V, real-machine log]**. The Windows PMF driver with a period of 0: **[U]**.
- How to test: boot Ubuntu through the loader, check that `linux_sleep.sh log` reports `heartbeat fix: active`, remove `acpi=strict`, and use it for a few hours. If it still restarts, add `modprobe.blacklist=amd_pmf`: if that fixes it, something else in this driver is involved; if not, the heartbeat is not the cause.
