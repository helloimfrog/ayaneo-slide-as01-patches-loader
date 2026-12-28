# 4. BIOS

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../AGENTS.md).

## 4.1 Flash map (16G version, offsets in the file)

| Offset | Contents |
|---|---|
| 0x0001000–0x0063900 | several TI USB-C PD firmware blobs |
| 0x0020000 | EFS (AMD firmware pointer table) |
| 0x0073000 | Parade PS8830 retimer |
| 0x0081000 | Microchip EC image (not the machine's EC, **[I]**) |
| 0x00C1000 (0x20000) / 0x00E1000 (0x40000) | fTPM NVRAM / PSP NV data (RPMC NVRAM). Specific to each machine |
| 0x0121000 / 0x0122000 | PSP L1 and its backup |
| 0x0123000–0x0124800 | ISH tables (slot A/B selection) |
| **0x0125000 / 0x0524000** | **slot A**: PSP L2 / BIOS L2 |
| **0x05B4000 / 0x09B3000** | **slot B**: PSP L2 / BIOS L2 |
| 0x1000000 (length 0x9B0000) | main FV. The nested FV with the logo starts at 0x1000090. The LZMA-compressed DXE FV is in file `9E21FD93` at 0x10D25C0 |
| **0x19B0000** (0x10000) | Vendor ROM: all FFh. Real machine: **Windows OEM key** (OA3/MSDM), key at `0x19B0014`, 29 characters **[V, dump]**. Not free space |
| 0x19C0000 (0x20000) | first NVAR store. The vendor ROM has only StdDefaults here |
| 0x19E0000 (0x20000) | second NVAR store. Vendor ROM: all FFh (section 4.7) |
| **0x1A00000 / 0x1D00000** | PEI/recovery FV, two identical copies of 0x300000 each |

Flash region table in `SmiFlash` (same PE32 in all three ROMs, table at file offset `0x5B0A`, entries of `0x4A` bytes) **[V]**. Meaning of the flags **[I]**:

| Flag | Regions |
|---|---|
| 0 (normal write) | ROM SIG `0x20000`, PSP L1 `0x121000`, ISH A `0x123000`, PSP L2A `0x125000`+0x3FF000, BIOS L2A `0x524000`+0x90000 |
| 1 (apparently preserved) | fTPM NVRAM `0xC1000`+0x20000, PSP NV DATA `0xE1000`+0x40000 |
| 2 (backup) | BACKUP REGION `0x5B4000`+0x48F000, PSP L1 backup `0x122000`, ISH B `0x124000` |

## 4.2 Copies that must be changed together

This table is correct for the three vendor ROMs **[V]**. For a real machine, see below.

| Data | Offset | Notes |
|---|---|---|
| Configuration APCB (0x128 B) | 0x525000, 0x534000, 0x9B4000, 0x9C3000 | 4 identical copies |
| Large APCB, with SPD data (0x169C B) | 0x528000, 0x9B7000 | 2 identical copies |
| PEI FV | 0x1A00000, 0x1D00000 | 2 identical copies |
| Slot A / slot B (PSP L2 + BIOS L2, including the APCBs above) | `[0x125000, 0x5B4000)` / `[0x5B4000, 0xA43000)` | byte-for-byte identical in all three ROMs |

In a **vendor ROM**, a byte changed at X in slot A must also be changed at X + 0x48F000. The BIOS directories of both slots point to the two PEI FV copies above. **The main FV (DXE, Setup, logo) has only one copy**: slots A/B cannot recover from a fault there **[I]**.

**Dump of the real machine [V, dump].** Slots A and B are no longer the same. The machine writes only slot A, so slot A is apparently the one in use **[I]**:

- The first small APCB (`0x525000`) was rewritten: its length is `0x348` instead of `0x128`, and its checksum is correct. There is an extra `GNBG` group before `TOKN`, so the UMA token moved from `+0x118` to `+0x338`. The other three small copies and both large APCBs still match the vendor file.
- `[0x537000, 0x577000)` (BIOS directory type `63h`) holds an `APOB` block written by the machine, apparently RAM initialization data **[I]**. The vendor file has FFh there.
- The main FV, both PEI copies, the EFS and the ISH tables match the vendor file.

**So with a dump:** read each APCB, find the token by structure, change it, then recalculate that copy's own checksum. Do not use a fixed offset, and do not copy using X + 0x48F000.

APCB structure: a `0x80`-byte header, with the length at `+0x08`. Each group has a header made of a 4-byte signature, u16 id, u16 header length, u16 version, u16, u32 size. Inside are types with 16-byte headers. The `TOKN` group (id `0x3000`) holds u32 token/value pairs; types 0/1/2/4 look like bool/u8/u16/u32 **[I]**.

The large APCB also has token `0x37B1F8CF` (0x529654, 0x9B8654), with value 0x20 in all three ROMs. This is **not** a missed copy of the UMA value; do not change it along with the others.

APCB checksum: the byte at `+0x10`, chosen so that all bytes within the length stored at `+0x08` add up to 0 mod 256. Checked and correct for all 6 APCBs in all 3 ROMs.

## 4.3 Signatures and protection

- **Aptio capsule** (RSA2048/SHA256) at 0x125244C (16G), 0x1252414 (32G), 0x125242C (64G). UEFIExtract 0.40.0 reports both `Signature: valid` and `Root signature: valid` for the three ROMs **[V]**. The signed ranges cover almost the whole ROM. **A change inside a signed range breaks the signature, and there is no private key to sign it again.**
- Examples outside the capsule's `Signed range` entries **[V]**: the logo FV `[0x1000090, 0x1020090)`, the EFS `[0x20000, 0x21000)`, the Windows key region `[0x19B0000, 0x19C0000)` (**must not be overwritten**) and the FFh region `[0xA43000, 0x1000000)`. Check the log of the exact ROM before any change. Being outside does not prove that a blank region is usable or that AFU accepts the change.
- **Capsule signature in a dump:** UEFIExtract reports `Signature: invalid`, `Root signature: valid`, because the signed ranges include NVRAM, APCB and APOB, which the machine writes itself **[V, dump]**. That machine still boots, so this signature is apparently not checked at boot **[I]**. This says nothing about PSB, about modified code, or about whether AFU accepts the image.
- **Logo [V]**: in FFS `7BB28B99-61BB-11D5-9A5D-0090273FC14D` at `0x1000108`, length `0x45F`. The GUID-defined section is at `0x1000120`, with LZMA data `[0x1000138, 0x1000567)`. After decompression, skip the 4-byte raw header to reach a 1920×1080, 4 bpp BMP. Writing a BMP straight to the start of the FV would destroy the header. The `IMG-012` warning at `0x1000090` is already present in all three original versions.
- **Secure Flash is on, so AFU cannot load any modified image [V, photo of the real machine].** AFU 5.15.02 prints `System Secure Flash ... Enabled`. On 2026-12-25 a real write (`/p /b /k /l /x`) of image `e5dada4d…` stopped after `Loading File To Verify Memory ... Done` with `18 - Error: Secure Flash Rom Verify fail.`, exit code 24. The screen showed no erase or write line, so the chip was apparently not changed **[I]**; it has not been read back to confirm. There is no key to sign the image again. Do not try again with other flags: loading a modified ROM needs an external programmer.
- **Passing `/D` does not mean the image can be written.** For the same image, `/D` reported `Pass` for every item, exit code 0 **[V, photo of the real machine]**, although UEFIExtract reports `Signature: invalid` **[V]**. `/D` only shows that the file has the right structure and is for this machine.
- **Secure Boot on the dumped machine [V, dump, 2026-12-23].** PK, KEK and one key in `db` are self-made keys from 2026-11-13, apparently created by `sbctl` **[I]**. The "Database Key" certificate has SHA-256 `0380CB5C8EE83B661FDF8625C7E9B55E7DE4144303C7D5F6CF9322477A68DC9F`. `db` also holds Microsoft CAs (2011 and 2023). Whether the private keys are still on the machine: **[U]**. **Do not choose `Restore Factory Keys` or `Reset To Setup Mode`**: that loses the self-made keys. Setup has an `Append` item for adding to `db` from a file **[V]**.
- **PSB (Platform Secure Boot): the evidence is mixed, and the fuse state of the CPU is [U].**
  - For: the BIOS directory has an RTM public key of type 05h (0x524400, 0x9B3400), and that key states the usage `8h (platform secure boot)` **[V]**.
  - Against: there is no RTM signature entry of type 07h **[V]**.
  - The effect depends on the verified region and the machine's configuration **[U]**. Do not conclude from the capsule signature alone whether the machine will boot. **Check on the real machine before modding.**
- `AmdSpiRomProtectDxe` registers function `0x82C` to run at **ReadyToBoot** **[V]**. The function reads 16 bytes from `0xFEC10000`; if any byte is not FFh, it writes `06h` to `0xFEC10009` and clears bits 22–23 of `[0xFEC10000]` **[V]**. This looks like blocking the SPI write command `06h` and locking the registers **[I]**. The module sets no address range. `AmdSpiRomProtectPei` only calls one PEI service and exits; it locks nothing **[V]**.
- `SmiFlash`, `FlashDriverSmm` and `PrepareWhiteListSmm` contain the string "AMD rom armor" **[V]**. Whether ROM Armor is on: **[U]**. If it is, SPI writes from the operating system may be blocked **[I]**.
- Voltage, model and location of the SPI chip: **[U]**. `FlashDriver` supports chips from many vendors, so it does not help to guess. Read the marking on the chip before attaching a programmer; mixing up 3.3 V and 1.8 V can destroy it.

## 4.4 Differences between the three RAM versions **[V]**

- **32G and 64G** have an identical region `[0x19C0000, 0x19E0000)`. Their large APCBs differ in 8 bytes: `+0x0C`, `+0x0D`, `+0x10` and the 5 positions below. Their small APCBs differ in only 3 bytes: `+0x0C`, `+0x0D`, `+0x10`. About 20 modules (Setup, AMITSE, Nvram…) differ by a few bytes, partly build dates and times; because the DXE FV is LZMA-compressed, a raw diff is very large. Compare module by module after decompression.
- **16G and 32G** also differ in:

| Item | 16G | 32G / 64G |
|---|---|---|
| UMA (iGPU VRAM), APCB token `0x37B1F8CF` | 0xC00 = 3 GB | 0x1800 = 6 GB |
| Default of `NB Azalia` (`AmdSetupPHX`+0x184) | 0 (Disabled) | 0x0F (Auto) |
| Large APCB, 20 bytes at +0x971 | `MT62F1G32D2DS-026 WT` | all 0 |
| Large APCB, 3 bytes at +0x986 | `80 2C 42` | `00 00 00` |
| AMITSESetupData after decompression | 161880 bytes | 161888 bytes, same in 32G and 64G |

**Do not identify the RAM version by the SPD string or the UMA value.** All three have `MT62F1G32D2DS-026 WT` at +0x581 of the large APCB. The 16G version has the string again at +0x971. 32G and 64G share the same UMA but have different memory data. Compare the SHA-256 of the whole ROM with the correct RAM version.

| Relative offset in each large APCB | +0x895 | +0x896 | +0x89C | +0x8A0 | +0x8A8 |
|---|---|---|---|---|---|
| 16G | 21 | 95 | 02 | 00 | AA |
| 32G | 21 | B5 | 0A | 48 | AA |
| 64G | 29 | F5 | 49 | 51 | B4 |

These hex bytes are for comparison. The meaning of each field is **[U]**. Do not convert between RAM versions by copying them.

The UMA default is not only in the APCB: `CbsBasePeiPHX`, `CbsBaseDxePHX`, `CbsSetupDxePHX`, `CbsSetupSmmPhx` and the variable `AmdSetupPHX` in StdDefaults (0x19C0000) change with it. Changing only the APCB leaves the Setup default out of step with it.

In the vendor ROMs the token is at APCB+0x118 and the u32 value at APCB+0x11C. Token `0xB331378E` at APCB+0x120 also differs, meaning **[U]**.

## 4.5 Important modules

| Module | GUID | Role |
|---|---|---|
| Setup | `899407D7-99FE-43D8-9A21-79EC328CAC21` | BIOS menus |
| AMITSE | `B1DA0ADF-4F77-4070-A88E-BFFE1C60529A` | Setup interface, decides which menus appear |
| AMITSESetupData | `FE612B72-203C-47B1-8560-A66D946EB371` | LZMA-compressed Freeform **[V]**, how it selects menus **[U]** |
| CbsSetupDxePHX | `95BA4462-7EF0-49A3-9702-6896C39E414C` | AMD CBS |
| AmdPbsSetupDxe | `BBB77CB9-762D-436C-AC40-8EE4901C3446` | AMD PBS |
| AodDxe | `442BA91E-B0A8-499F-94F7-2E922C9AAE0D` | overclocking |
| OEMGfxUMASizeDxe | `EE970ADE-A2CF-4FDC-B3CE-8C0C9C69F731` | changes UMA according to the EC (section 4.6) |
| BatteryInfoDxe | `23F0F40F-686D-45E4-B26E-11F9F265CF66` | battery information, talks to the EC through 62/66 |
| OEMECPei | `B1BE2060-4EF0-49ED-AD8A-2F7230573034` | **empty stub**: the entry point is only `xor eax,eax; ret` **[V]** |
| ScreenRotation | `CCF9768E-73A0-45A9-BA1D-0C56818E3A3A` | rotates the Setup screen (variable `ScreenRotationPolicy`, section 4.9) |
| SmiFlash / SecSMIFlash | `BC327DBD-…` / `3370A4BD-…` | flashing through SMI |
| OA3 / OA3_SMM | `76D5CF91-0C55-434E-97C2-D2825C82E610` / `8434DA1F-5CEB-402E-A93C-038CBE0F3F0E` | refers to `0xFF9B0000` and `MSDM` **[V]**, apparently builds the MSDM table from the Windows key at `0x19B0000` **[I]** |
| DSDT | `C118F50D-391D-45F4-B3D3-11BC931AA56D` | main ACPI table, along with more than 50 SSDTs |

## 4.6 `OEMGfxUMASizeDxe`: the EC controls the VRAM size **[V, code read]**

The module's PE32 is the same in all three ROMs (SHA-256 `f9022cd807742ff5811a21e5d41a7c7c74848291f588507f03241831d23c717a`). The addresses below are in the extracted PE32. When DXE runs, the module does the following.

1. It reads EC RAM `0x9F` (low byte) and `0xA0` (high byte) with command `80h` and combines them into a number of MB.
2. At `0x582–0x59B` it computes `(high << 8) + low`. After finding the protocol, it reads token `0x37B1F8CF` at `0x5CB`.
3. If the EC's number is nonzero and differs from the token, it requests a write at `0x5EE`. The success path then calls the protocol at `0x604` (saves the APCB **[I]**), even when the token was not changed. Only the path that requested a write and got no error calls the reset at `0x623`. No separate check of the token read result was found before the comparison at `0x5D5`.

**Risk of a partial write.** The two bytes are read separately. If only one byte was updated before boot, the BIOS may use a wrong combined value. Do not test-write them. `0` skips the change request; it does not restore the old value. The IFR uses u32, and `Auto = 0xFFFFFFFF` cannot be expressed in the EC's u16 pair.

The EC code has no direct DPTR reference to `0x049F`/`0x04A0`, so the value is apparently written by host software (for example AYASpace) **[I]**. The module does not check that the value is valid: writing an odd number may leave the machine unable to boot. Values present in the IFR (MB): 64, 80, 96, 128, 256, 384, 512, 768, 1024, 2048, 3072, 4096, 6144, 8192, 16384 **[V]**.

An EC reset clears these two bytes to 0 (section 5.2) **[V]**. The EC is not reset when only the host restarts **[I]** (the UMA feature needs the value to survive a restart; not tested on the machine), so the value may still apply on the next boot.

**A broken EC can hang the BIOS.** None of the loops that wait on port `66h` in this module (`0x4E4–0x580`) has a timeout **[V]**. If a modified EC does not answer command `80h`, the machine stops here. The module writes `EBh` (waiting for IBF) and `ECh` (waiting for OBF) to port `80h`, which can help with diagnosis.

## 4.7 Setup variables

`AmdSetupPHX`, GUID `3A997502-647A-4C82-998E-52EF9486A247`, length 0x67F:

| Offset | Type | Meaning |
|---|---|---|
| 0x17C | u8 | iGPU Configuration (0 off, 1 UMA_SPECIFIED, 2 UMA_AUTO, 3 GAME_OPTIMIZED, 15 Auto) |
| 0x17E | u32 | UMA Frame buffer Size, in MB |
| 0x184 | u8 | NB Azalia (audio) |
| 0x1B8 / 0x1B9 | u8 / u32 | SPL control / SPL (mW) |
| 0x1BD / 0x1BE / 0x1C2 / 0x1C6 | u8 / u32 / u32 / u32 | PPT control / fast PPT (mW) / slow PPT (mW) / slow PPT time (s) |
| 0x1CA / 0x1CE | u8 / u32 | STAPM control / Tskin time constant (s) |
| 0x1CB / 0x1CC / 0x1CD | u8 each | System Temperature Tracking / STAPM Boost Override / STAPM Boost |
| 0x243 | u32 | APU-only sPPT (mW) |

Offsets count from the start of the payload; multi-byte numbers are little-endian. In the three vendor ROMs, the `AmdSetupPHX` NVAR in StdDefaults starts at `0x19C07ED`, its payload at `0x19C0804`, UMA at `0x19C0982`, Azalia at `0x19C0988` **[V]**. When reading a live variable, check its GUID, its size and the tool's header part again.

**Finding a variable in a dump.** The offset changes after every write, so read by structure:

1. Read both stores, `0x19C0000` and `0x19E0000`. The active store is apparently the one with the larger `MonotonicCounter` **[I]**; the other keeps old values. In the dump that was examined, the active store is `0x19E0000`.
2. Each entry: `NVAR`, u16 size, u24 `next`, u8 attributes (`80h` valid, `10h` has an extended header, `08h` data only, `04h` GUID is in the entry, `02h` ASCII name, `01h` runtime). Without `04h`, the entry only stores an index into the GUID table, which is filled from the end of the store downwards.
3. On an update, the BIOS adds a "data only" entry and links it with `next`. The current value is the **last entry of the chain**. Reading the first entry gives an old value.

Other variables: `AMD_PBS_SETUP` (`A339D746-F678-49B3-9FC7-54CE0F9DF226`, 0x500 B), `AodSetupPhx` (GUID `5ED15DC0-EDEF-4161-9151-6014C4CC630C`, 0x1A8 B).

The Setup form has Main, Advanced, Chipset, Security, Boot and Save & Exit, with links to AMD CBS and AMD PBS. Many items are hidden by `SuppressIf` (Setup 160, CBS 213, AOD 100, PBS 44). Which menus really appear on the machine is still **[U]**.

`AMITSESetupData` (`$SPF`, 32G version) has an offset table at `0x28`, a list of 147 pages at `0x60` and a control area at `0x33E0`. The fields suspected to be flags and conditions are 0 on every page and every control **[V]**, so no static hide flag was found here. In the Advanced form, the AMD CBS and AMD PBS links have no `SuppressIf` **[V]**.

## 4.8 ACPI and the EC

- EC: `\_SB.PCI0.SBRG.EC0`, ports 62h/66h, region `ECF2` of `0xFF` bytes (offsets `0x00–0xFE`). DSDT.aml is the same in all three ROMs **[V]**.
- `_Q0A` AC power change, `_Q0B` battery, `_Q0C`/`_Q0D` lid.
- **Field name conflict [V]**. `EC0._Q0A` writes `SHIP = Zero` when AC is present. `SHIP` is at offset `0x07`, which is also where the EC initializes the build month. A value read at runtime may differ from the month. Do not infer an EC function from a DSDT name alone.
- `BAT0._BIF` returns fake strings: "Li-ion Real Battery", serial "123456789", "Amd Battery".
- The DSDT and SSDTs are the same in all three ROMs **[V]**. At boot the firmware renames some objects, for example `M042` to `Z009`. An SSDT extracted from the ROM calls `EC0.M042`, which the DSDT does not have, but that is not an error. **Do not load a DSDT extracted from the ROM into Windows**: its GNVS address is a placeholder. Patch only the live tables.
