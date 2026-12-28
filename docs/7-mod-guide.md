# 7. Guide by type of mod

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../AGENTS.md).

These have run on a real machine: the ACPI loader (section 4.9), the EC images that stop the fan during sleep (section 5.10), and one fan stop through I2EC ([04-sleep-fan](../patches/04-sleep-fan/README.md)). The rest has not been tested. Do not infer a safety level from the order of the table. Runtime actions can still affect heat or charging, or cause a lasting write on the next boot.

| Goal | Location | Method and risk |
|---|---|---|
| Charge limit / bypass | XDATA 0x91D1 | Compare the driver, the model and the EC version. See both conditions in section 5.6 |
| Custom fan | XDATA 0x91C8, 0x1804 | The host write path is confirmed on the real machine ([04-sleep-fan](../patches/04-sleep-fan/README.md)), but rule 9 forbids writing these two bytes and there is no automatic return path. Keep it automatic, see section 5.5 |
| LED | XDATA 0x9187 and the two write groups in section 5.7 | No flashing needed. Write only the ranges in rule 9 |
| VRAM size | EC RAM 0x9F/0xA0 | The BIOS may write the APCB and reset. The IFR list does not guarantee that a value works with each RAM version. An EC reset clears the value to 0. See section 4.6 |
| Power limits, CBS settings | variable `AmdSetupPHX` | Write the UEFI variable. Back up the variable first. A wrong value may leave the machine unable to boot |
| Default fan curve, charge current | EC 0xA5D4, 0xABCB | Patch the EC image. If it breaks, an external way to program the EC is needed |
| Logo | FFS 0x1000108, section 4.3 | Keep the FV, FFS, section and BMP structure. Decompress again to check |
| Opening hidden menus | Setup's IFR, AMITSE data | Inside the compressed DXE FV and the signed range: breaks the capsule signature |
| Fixing ACPI/DSDT | file `C118F50D` | Use the loader in section 4.9, no flashing needed. Changing it in the ROM is like the row above |
| RAM configuration (APCB) | section 4.2 | Change every copy, recalculate the checksums. Highest risk of not booting |

## EC patch procedure

1. Check the SHA-256 of the original file and copy it elsewhere.
2. Read the function with `func`, find its callers with `calls`, look for conflicts with `xref`.
3. Prefer changing constants in place and keep instruction lengths. Do not use `0x1B000–0x1FFFF` (section 5.8). Before adding code, verify that the FFh area is unused, in the right bank and large enough, that no instruction is cut, and that registers, flags and the stack are preserved. `LJMP` does not change the bank.
4. The file size must stay exactly 131072 bytes. Do not touch the path for reflashing the EC by software, which includes:
   - the whole common area `0x0000–0x4FFF`: header, vectors, interrupt handling, main, dispatcher, port 66h command handling, bank switching, thunks, Keil helper functions and table `0x3980`;
   - in bank 0: the flash write block `0x800C–0x8C96`, `0xE1ED–0xE285` (copies the flash code to RAM), and the second entry path `0xDDBC–0xDECE`, `0xFADA–0xFB37`.

   The fan, charging and LED code in sections 5.5–5.7 is outside these areas.

   A patch elsewhere can still block this path if it hangs the main loop. Then only external programming is left.
5. Run `check` and disassemble the affected branches again. With `cmp -l original.bin mod.bin`, positions start at **1** and byte values are **octal**. Compare every difference with the list of allowed offsets and bytes. Stop if there is an unexpected change.
6. Confirm that the patched version still answers command `80h`. If not, the BIOS may hang at startup (section 4.6).

## BIOS patch procedure

1. Choose the ROM that matches the RAM and check its hash. It is best to patch a dump of that same machine, to keep its Windows key, fTPM NVRAM and NVRAM. When using a dump, first read the real-machine dump part of section 4.2.
2. Find the signed ranges and the number of copies (sections 4.2, 4.3).
3. Patch, recalculate the checksums (APCB, FFS, FV) and compress again if needed.
4. Open the result with UEFIExtract and compare the log, signed ranges, checksums and each decompressed module **with the exact input image**. If there is a new parse error, an unexpected change, or a signature that was valid no longer is, stop before flashing. A real machine's dump already has an invalid capsule signature (section 4.3), so for a dump that line says nothing. A correct checksum does not restore a signature.
5. Check the PSB state on the real machine before flashing.
