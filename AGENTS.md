# AGENTS.md: AYANEO Slide firmware (board `AS01`)

Background for patching, fixing and modding the AYANEO Slide firmware. The repo holds two stock firmware packages: **BIOS** (AMI Aptio V, AMD Phoenix FP7) and **EC** (8051 core, ITE IT557xE family according to the script header **[I]**, actual chip ID **[U]**).

Confidence labels:

- **[V]** (verified): based on bytes, machine code or tool output from files in the repo. It may come from an earlier analysis. Check the part you intend to change again. **[V, dump]** means it was read from the 32G BIOS dump or the EC dump of one real machine; dumps are not committed to the repo, and another machine may differ.
- **[I]** (inferred): a conclusion from evidence, not proven.
- **[U]** (unknown): not known. Never treat it as true when writing a patch.

Lines without a label come from code, tools or vendor documents but were not checked independently. Read the bytes or code again before relying on them for a patch.

The analysis is static, plus a BIOS dump (32G version) and an EC dump from a real machine. **On 2026-12-24 the user flashed a modified EC (section 5.10) on a real machine, and the machine powered on again. The BIOS has never been flashed.** [V] about a file applies only to the exact SHA-256 in section 2. File offsets start at 0. A range `[a, b)` ends just before b. Keep these apart: file offset, banked CODE address, XDATA, EC RAM offset and host I/O port.

**Start with `python3 tools/verify_stock.py` from the project folder.** Stop if it fails. Section 6 says what it covers. Do not run BAT, EFI or NSH files to check them.

---

## 1. Mandatory rules

1. **Do not modify the vendor's original files.** Copy them elsewhere, patch the copy, and keep the original for diffing. Check the hashes in section 2 before you start. For a private dump, record its own SHA-256 and check the layout and every copy again before applying offsets.
2. **Do not flash unless the user has clearly asked for it.** A bad flash can leave the machine unable to boot.
3. **There must be a way back before a modified image is flashed:** a 32 MiB SPI dump of that same machine (read twice, hashes must match), an EC dump, and an external programmer. Keep both EC reads separately and compare their size and hash. Confirm that the programmer supports the exact chip and voltage, and how each chip type is recovered. The BIOS dump contains NVRAM and the machine's **Windows product key** (section 4.1) **[V, dump]**. Keep it private, do not commit it, and do not print the key to a log. Matching hashes do not rule out two reads that are wrong in the same way. An EC dump from a healthy machine **may differ from the vendor file** in the areas the EC writes itself (section 5.8). Do not call a dump bad only because its hash differs from the vendor file. Section 3 has the scripts and how to judge a dump. The modified EC images in section 5.10 were flashed without an external programming method, because the user accepted the risk; that does not waive this rule next time.
4. **Match the RAM version.** The vendor warns that flashing the wrong 16G/32G/64G version leaves the machine unable to boot.
5. **A BIOS patch must change every copy** (section 4.2) and recalculate each copy's checksum. Changing only one copy is an error. In a dump from a real machine the copies can differ: patch each one separately, and do not copy bytes from one to another.
6. **Every patch must state:** offset, old bytes, new bytes, reason, confidence. Record the RAM version and the input and output SHA-256. The script must check the size, the hash and all old bytes before it creates a new file. It must stop if anything is wrong or the target already exists.
7. **Change one thing at a time**, and prefer methods that need no flashing (section 7).
8. Do not flash files made by `tools/ec8051.py split`. They are for analysis only.
9. **Do not scan, probe or test-write I2EC (4E/4F).** One `DDh` byte written to XDATA `0x96F0` makes the EC erase its own flash, at address 0 by default (section 5.8). When the user asks, only these XDATA addresses may be written: `0x91D1` (charge limit), `0x9187` (LED flag), `0x9170–0x9186` and `0x91B0–0x91C6` (LED data and trigger bytes). Do not write `0x91C8` or `0x1804`: the exception of 2026-12-24 for the old USB loader has expired, because nothing in the current loader needs it, and that loader only reads `0x91C8` just before it flashes the EC. Every other address is forbidden, including the ones mentioned in section 5. Writing two bytes past `0x91C6` hits `0x91C8`, the flag that turns fan control off.

---

## 2. File inventory

Source: `bios/` comes from the vendor package `AS01-BIOS-20240606-CN` (folder `AYANEO/`), `ec/` from the package `SLIDE_EC_20240628` (folder `EC/`). The repo keeps only the files needed for analysis and flashing, with names and contents unchanged. The readmes, release notes and `bootia32.efi` (32-bit bootloader) were left out.

### BIOS: `bios/{16G,32G,64G}/`

| File | Size | SHA-256 |
|---|---|---|
| `16G/E.AS01_A_AYA_V.D16.M2.006.202406061707` | 32 MiB | `b42ac1fc53d93780c761d4f54142d06913b3e89fb02eb6020ac2a9cedc0f29df` |
| `32G/E.AS01_A_AYA_V.D32.M3.006.202406061711` | 32 MiB | `9e11ac5aff605d4ed5bc6d37da9e8a7f78e0d604e190fe9b47df7dfa9d9af64f` |
| `64G/E.AS01_A_AYA_V.D64.M4.006.202406061720` | 32 MiB | `0c3f2990ac983ae573441aa5eacd4eaf95df454f54a2249ae07a79e9e4033d23` |
| `AFUWINx64.exe` (AFU 5.15.02.0078) | same in all 3 folders | `9476498ae0bf344c3a573f3f995a621033be45fe8daff9bbcd25e4cceae72e6d` |
| `amigendrv64.sys` | same in all 3 folders | `ffc72f0bde21ba20aa97bee99d9e96870e5aa40cce9884e44c612757f939494f` |

- `01_start.bat` differs only in the ROM name. The script calls AFU and the ROM by name in its own folder, so each folder must keep all four files.
- Vendor release note (2024-06-10): fixes low performance in some D3D11 games at low power, and a rare screen flicker at low brightness.
- AGESA: `PhoenixPI-FP8-FP7 1.0.0.1g` **[V]**.

### EC: `ec/`

| File | Size | SHA-256 |
|---|---|---|
| `ITE_Eii_00_AS01_A_V02001B.T6.bin` | 131072 B | `c710986f9f89c84d27d386f3b618adbe53659239e55519199f7c3f138f4282cb` |
| `ifu.efi` (ITE Flash Utility 2.3.1a) | 106336 B | `16c0827384c6b4509799d02d7560b413642e413582591b49fd6f428896b28176` |

- The `ec/` folder keeps the layout of the vendor's USB root: `FEC64.NSH`, `EFI/BOOT/Startup.nsh` and `EFI/BOOT/BootX64.efi`.
- Vendor readme: this EC version adds **bypass power supply** (direct power, not through the battery).
- EC version read from the code: `0.1B.1`, build `2024-06-27 11:58:43` **[V]**. The dumped machine runs exactly this version (section 5.9), so the EC analysis in section 5 applies to it as is **[V, dump]**.

All 17 vendor files in the repo are listed in [stock.sha256](tools/stock.sha256), including the EFI bootloader and the scripts. The hashes record the current set of files; they do not prove where it was downloaded from.

### Misleading metadata

- The comment at the top of `FEC64.NSH` says `EC_AB08_V8_3_0_0_59.bin`, 2023/12/02. It is an old comment from another project. The command below it still flashes the correct AS01 file.
- The string `INTEL ADL` in the EC is left over from a template; the date and time next to it are real.
- The BIOS contains a Microchip EC image at 0x81000, apparently left over from an AMD reference board **[I]**. The machine's real EC is ITE.
- The ASCII string `AYANEO` was not found in the three raw ROM files **[V]**. The DMI strings `AYANEO`, `SLIDE`, `AS01` are in the static SMBIOS table in the compressed DXE FV, file `DAF4BF89-CE71-4917-B522-C89D32FBC59F` **[V]**.

---

## 3. The vendor's flashing procedure

### BIOS (Windows, administrator, on AC power)

```
AFUWINx64 <rom> /p /b /n /k /l /x /Shutdown
```

| Flag | Effect |
|---|---|
| `/p` `/b` | write the Main BIOS, the Boot Block |
| `/n` | write NVRAM. Current settings may be lost **[I]** |
| `/k` `/l` | write all non-critical blocks, all ROM holes |
| `/x` | may skip the ROM ID check **[I]**. Do not rely on AFU to stop the wrong RAM version |
| `/Shutdown` | power off after flashing |

The flag descriptions are strings in the exe; pairing letters with descriptions follows common AFU usage **[I]**. There is no `/r` (preserve SMBIOS). After the machine powers off, wait 10 minutes; the first boot takes longer than usual (from the readme).

### EC (UEFI Shell)

**Autorun warning [V].** `EFI/BOOT/Startup.nsh` checks `fs0:` to `fs8:` in order. Each time it finds `FEC64.NSH` it sets the variable `test` again, so the last matching drive wins. The script calls `FEC64.NSH` without asking for confirmation. Do not boot this USB kit to reach a shell for checks or backups.

The vendor readme describes a FAT32 USB drive with the contents of `ec/` in its root, AC power connected, then F7 and boot from USB. The vendor mentions trying again if the screen goes black and the machine restarts by itself. Do not apply that blindly to an ACK error, a write error or a modified image.

```
mm 66 DD -w 1 -io        (twice)
ifu ITE_Eii_00_AS01_A_V02001B.T6.bin 0
```

Behavior of `ifu.efi`, read from decompiled code:

- It sends command `DC` through port 66h, the EC answers `33h` and enters follow mode. It then erases, checks the erase, writes, and checks the write, block by block **[V]**.
- If it gets a byte other than `33h`, the program prints "EC ACK Fail" and **keeps going**. If no byte comes back, the loop that waits for port `66h` bit 0 in `0x43D0` has no clear timeout **[V]**.
- No signature or model check was found in the flash routine 0x43D0 **[V]**. The parser at `0x4CE0` only compares a nonzero argument with the size rounded up to KiB. The script passes `0`, which skips that comparison **[V]**. Check independently for exactly 131072 bytes and the correct hash.
- **A failed verify is not retried.** When the erase check or the write check fails, `0x43D0` sends `FE` (or `FC` with `/j`) and exits **[V]**. The EC leaves flash mode with a half-written image and may not run again **[I]**. An external programming method must exist before flashing, even for the original file.
- `ifu` reads the chip ID. For IDs `8631h`, `8632h`, `8638h` it sends `DE` by itself without `/e`, or `DD` with it **[V]**. `DE` changes `0x009F` from `4Fh` to `0Fh`, which changes the target flash region **[I]**. The ID on AS01: **[U]**. Keep the vendor script as it is; do not add or remove flags.
- **`/S` reads the EC flash to a file, but it still puts the EC into flash mode.** The save branch at `0x4CE0` opens `ITEFW.bin` with `wb+` (overwrites it), sends `DC`, continues even after a wrong ACK, calls `0x2C74` (read ID) and `0x422C` (read data), then sends `FE`, or `FC` with `/j` **[V]**.
  - The SPI opcodes on this branch are only `9F`, `AB` (only when the first ID byte is 0), `04`, `05` and `0B` (Fast Read from address 0). There is no `06`, erase or write opcode **[V]**.
  - The number of 32 KiB blocks is the argument divided by 32, so `/S 128` reads 131072 bytes **[V]**. "Save OK!" is printed without checking the result of the file write **[V]**.
  - `FE`/`FC` is sent before the call `0x5AFE → 0x9F4C` at the end of the program **[V]**. `0x9F4C` looks like the step that closes the file, so without `/j` the EC resets first and the file may be cut short **[I]**.
  - `/k` skips the `AE` command sent to port `64h` **[V]**.
  - If the first argument is a file name instead of `/S`, the program takes the **flash** branch. Do not leave an EC image on the USB drive used for dumping.
  - On a real AS01, `/S 128 /j /k` read all 131072 bytes and the file was not cut short **[V, dump]**. The second read worked in the same session, so after `FC` the EC accepted `DC` again **[I]**. Fan, charging and keyboard after a dump: **[U]**, not checked separately.

### Dumping a real machine

Run these only when the user asks. `dump_bios_windows.bat` ran correctly on a 32G machine **[V, dump]**. `dump_ec.nsh` also read the EC correctly, twice with identical results **[V, dump]**. `dump_bios_linux.sh` has not run on real hardware. Keep dumps outside the repo, or in an `as01-dump-*/` folder at the repo root (gitignored; `build_bios_acpi.py` writes only there). Do not commit them.

| Script | Where it runs | What it does |
|---|---|---|
| [dump_bios_windows.bat](tools/dump_bios_windows.bat) | Slide, Windows, administrator | AFU `/O`, reads the BIOS twice. Needs `AFUWINx64.exe` and `amigendrv64.sys` in the same folder, or the repo layout |
| [dump_bios_linux.sh](tools/dump_bios_linux.sh) `spi [chip]` | another PC with a CH341A | reads the SPI chip twice; both reads must match |
| `dump_bios_linux.sh info` | Slide, Linux | DMI, ACPI, UEFI variables, 256 bytes of EC RAM. Does not dump the BIOS |
| `dump_bios_linux.sh compare A B` | any machine | compares two BIOS dumps. Still returns exit code 0 when there is an `OUTSIDE NVRAM` line |
| [dump_ec.nsh](tools/dump_ec.nsh) | Slide, UEFI Shell | `mm 66 DD` twice like the vendor script, then `ifu /S 128 /j /k`. Reads twice in one run: `ec1.bin`, waits for a key, then `ec2.bin` |
| [collect_windows.bat](tools/collect_windows.bat) | Slide, Windows, administrator | read-only: sleep information, drivers, live ACPI tables, minidumps. The first version ran correctly on the real machine. The version that also records interrupts during sleep (`interrupts.etl`) and `powercfg /energy` ran correctly too |
| [deep_sleep_test.bat](tools/deep_sleep_test.bat) | Slide, Windows, administrator | temporarily disables the `AZAL` controller, waits for a 3-minute sleep, prints the seconds of deep sleep, then enables it again. Restart afterwards to get Realtek audio back. Ran correctly on the real machine |
| [freeze_apps.bat](tools/freeze_apps.bat) | Slide, Windows, administrator | the first run enables the `dam` driver again and restarts; the next run measures one sleep: how long apps were frozen, and the power draw. Undo: `sc config dam start= disabled`. Ran correctly on the real machine |
| [hibernate.bat](tools/hibernate.bat) | Slide, Windows, administrator | enables Hibernate, turns off Fast Startup, then hibernates once as a test. Undo: `powercfg /h off`. Has not run on the real machine |
| [install_windows.bat](tools/acpifix/install_windows.bat) | Slide, Windows, administrator, run from the `out/usb` folder | signs the loader and installs it on the internal drive (section 4.9). Type `remove` to uninstall. The recorded tests only used simulated Windows commands. A loader is already on the real machine's internal drive (section 4.9), so one of the two install scripts has apparently run there **[I]** |
| [install_linux.sh](tools/acpifix/install_linux.sh) | Slide, Linux, `sudo`, run from the `out/usb` folder | same as above. `remove` uninstalls. Ran correctly on Alpine in QEMU. There is no log of it running on the real machine |
| [linux_sleep.sh](tools/linux_sleep.sh) | Slide, Linux, `sudo bash`, included in `out/usb` | finds where sleep hangs. Each call runs the next test; after a hang, start Linux again and run the same command. Order: 1 drivers only, 2 adds firmware and EC, 3 real sleep with a clock wake, 4 real sleep with a power button wake. The first step that hangs is retried with the PCIe ports kept awake (`ports`), and if it still hangs, without entering S0i3 (`shallow`); 3 times each, then once with a power button wake. On each call and after each wake, the script records 10 bytes of EC RAM from `0xB0` through `ec_sys` (read-only). A `START` without a `BACK` means a hang. `log` only collects logs. Steps 1 to 4 have run on the real machine; the script's `ports` and `shallow` modes have only run against a simulated `/sys` (the `ports` result in section 4.9 came from a command typed by hand) |
| [build_ec_sleepfan.py](tools/build_ec_sleepfan.py) | any machine | builds the EC image that stops the fan during sleep (section 5.10). Flashes nothing |
| [dump_ec_startup.nsh](tools/dump_ec_startup.nsh) | EC dump USB | calls `dump_ec.nsh` at boot. Copy it as `EFI/BOOT/Startup.nsh` |
| [afu_verify.bat](tools/afu_verify.bat) | Slide, Windows, administrator | `AFUWINx64 bios-mod.rom /D`: AFU checks the file, **writes nothing**. The older version (same `/D` command) ran on the real machine on 2026-12-25; the modified image passed every item |
| [afu_flash.bat](tools/afu_flash.bat) | Slide, Windows, administrator | checks the SHA-256, runs `/D`, asks for `FLASH`, **writes the BIOS with `/p`**, then reads the chip back to compare. **Locked** (`WANT=NONE`, `ORIG=NONE`), and it stays locked because the BIOS rejects modified images (section 4.3). This version has not run on the real machine |

- `/O` is described as "Save current ROM image to file" in AFU's strings **[V]**. On the real machine it read all 32 MiB, twice with identical results **[V, dump]**.
- Two AFU reads should differ only in `[0xC1000, 0x121000)` and `[0x19B0000, 0x1A00000)` **[I]**. Two programmer reads with the machine off must be identical.
- **Compare a dump with the vendor ROM of the same RAM version.** Besides those two regions, `compare` also reports `OUTSIDE NVRAM` for the APCB at `0x525000` and the APOB region `[0x537000, 0x577000)`. The machine writes both itself (section 4.2) **[V, dump]**. A difference anywhere else needs an explanation.
- Do not use `flashrom -p internal`: its Phoenix support is not verified, and it may probe the EC ports.
- **EC dump USB** (FAT32): put only `EFI/BOOT/BootX64.efi`, `ifu.efi` and `dump_ec.nsh` on it, plus `EFI/BOOT/Startup.nsh` copied from `tools/dump_ec_startup.nsh` if it should run by itself. Do not copy the vendor's `Startup.nsh`, `FEC64.NSH` or any `.bin` file. The autorun version starts reading after the shell's countdown; press ESC to skip it. Without `Startup.nsh`, type `fs0:` (or the correct USB drive), then `dump_ec`. `BootX64.efi` and `ifu.efi` are not digitally signed **[V]**, so with Secure Boot on this USB will most likely be blocked **[I]**. Save the BitLocker recovery key before changing Secure Boot. Use an **MBR partition table with a single FAT32 partition**: a USB of this kind has booted and dumped. A GPT USB formatted by macOS (with an empty EFI partition first) did not appear in the boot menu; the cause is **[U]**, possibly GPT or Secure Boot. On macOS: `diskutil eraseDisk FAT32 ECDUMP MBR diskN`, which erases the whole drive.
- Dump the BIOS before the EC. While it is being read, the EC turns interrupts off and stops its main loop (`0x0661`, `0x801B`) **[V]**, so fan and charging control are not updated. The wait loops in `ifu` have no timeout **[V]**. If it hangs, hold the power button; the flash contents are most likely intact **[I]**. If you see "EC ACK Fail", discard the result and do not retry.
- An EC dump passes when it is exactly 131072 bytes, both reads have the same SHA-256, and, for EC `00 1B 01`, the command below prints nothing. The command skips `0x4D` and `0x1B000–0x1FFFF` (section 5.8). Many printed lines mean a different version or a read of the wrong region. Section 5.9 has the real machine's result.

```sh
cmp -l ec/ITE_Eii_00_AS01_A_V02001B.T6.bin ec1.bin |
  awk '{o=$1-1; if (o!=77 && o<110592) printf "DIFF %05X\n", o}'
```

---

## 4. BIOS

### 4.1 Flash map (16G version, offsets in the file)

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

### 4.2 Copies that must be changed together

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

### 4.3 Signatures and protection

- **Aptio capsule** (RSA2048/SHA256) at 0x125244C (16G), 0x1252414 (32G), 0x125242C (64G). UEFIExtract 0.40.0 reports both `Signature: valid` and `Root signature: valid` for the three ROMs **[V]**. The signed ranges cover almost the whole ROM. **A change inside a signed range breaks the signature, and there is no private key to sign it again.**
- Examples outside the capsule's `Signed range` entries **[V]**: the logo FV `[0x1000090, 0x1020090)`, the EFS `[0x20000, 0x21000)`, the Windows key region `[0x19B0000, 0x19C0000)` (**must not be overwritten**) and the FFh region `[0xA43000, 0x1000000)`. Check the log of the exact ROM before any change. Being outside does not prove that a blank region is usable or that AFU accepts the change.
- **Capsule signature in a dump:** UEFIExtract reports `Signature: invalid`, `Root signature: valid`, because the signed ranges include NVRAM, APCB and APOB, which the machine writes itself **[V, dump]**. That machine still boots, so this signature is apparently not checked at boot **[I]**. This says nothing about PSB, about modified code, or about whether AFU accepts the image.
- **Logo [V]**: in FFS `7BB28B99-61BB-11D5-9A5D-0090273FC14D` at `0x1000108`, length `0x45F`. The GUID-defined section is at `0x1000120`, with LZMA data `[0x1000138, 0x1000567)`. After decompression, skip the 4-byte raw header to reach a 1920×1080, 4 bpp BMP. Writing a BMP straight to the start of the FV would destroy the header. The `IMG-012` warning at `0x1000090` is already present in all three original versions.
- The BIOS rejects a modified ROM when it is written with AFU (see below). Loading a modified ROM needs an external programmer.
- **Secure Flash is on [V, photo of the real machine].** AFU 5.15.02 prints `System Secure Flash ... Enabled`. AFU contains the strings `Secure Flash Rom Verify fail` and `Enable Secure Main BIOS Flashing`; `SmiFlash`, `FlashDriverSmm` and `PrepareWhiteListSmm` contain the string `AMD rom armor` **[V]**. **A real write was refused [V, photo of the real machine, 2026-12-25]:** the user ran the older `afu_flash.bat` (`/p /b /k /l /x`) with image `e5dada4d…`, and AFU stopped after `Loading File To Verify Memory ... Done` with `18 - Error: Secure Flash Rom Verify fail.`, exit code 24. The screen showed no erase or write line, so the chip was apparently not changed **[I]**; it has not been read back to confirm. There is no key to sign the image again, so **AFU cannot load any modified image**. Do not try again with other flags.
- **Passing `/D` does not mean the image can be written.** On 2026-12-25 `/D` ran on the real machine with image `e5dada4d…`: FFS Checksums, RomLayout, Capsule Header, File Size, ROM ID and Verification Status were all `Pass`, exit code 0 **[V, photo of the real machine]**. UEFIExtract reports `Signature: invalid` for the same image **[V]**, so `/D` apparently does not check the signature **[I]**. It only shows that the file has the right structure and is for this machine.
- **[afu_flash.bat](tools/afu_flash.bat)** accepts images by SHA-256, not by name. The script is locked (`WANT` and `ORIG` are `NONE`). Keep it locked for as long as the BIOS rejects modified images. If that ever changes, fill in the two values only when a new dump meets every condition: the two reads match outside NVRAM, the main FV matches `FV_SHA256`, `AMD_PBS_SETUP[0x38]` is nonzero in the last entry of its NVAR chain, and the modified image differs from the dump only inside the LZMA block. It uses only `/p`, apparently enough for the main FV **[I]**; `/b /k /l /x /n` are left out. After writing, the script reads the chip back and reports `WRITTEN`, `NOT WRITTEN` or `UNKNOWN`. Before flashing, the USB must hold loader version `6718d456…` or newer (section 4.9).
- **Secure Boot on the dumped machine [V, dump, 2026-12-23].** PK, KEK and one key in `db` are self-made keys from 2026-11-13, apparently created by `sbctl` **[I]**. The "Database Key" certificate has SHA-256 `0380CB5C8EE83B661FDF8625C7E9B55E7DE4144303C7D5F6CF9322477A68DC9F`. `db` also holds Microsoft CAs (2011 and 2023). Whether the private keys are still on the machine: **[U]**. **Do not choose `Restore Factory Keys` or `Reset To Setup Mode`**: that loses the self-made keys. Setup has an `Append` item for adding to `db` from a file **[V]**.
- **PSB (Platform Secure Boot): the evidence is mixed, and the fuse state of the CPU is [U].**
  - For: the BIOS directory has an RTM public key of type 05h (0x524400, 0x9B3400), and that key states the usage `8h (platform secure boot)` **[V]**.
  - Against: there is no RTM signature entry of type 07h **[V]**.
  - The effect depends on the verified region and the machine's configuration **[U]**. Do not conclude from the capsule signature alone whether the machine will boot. **Check on the real machine before modding.**
- `AmdSpiRomProtectDxe` registers function `0x82C` to run at **ReadyToBoot** **[V]**. The function reads 16 bytes from `0xFEC10000`; if any byte is not FFh, it writes `06h` to `0xFEC10009` and clears bits 22–23 of `[0xFEC10000]` **[V]**. This looks like blocking the SPI write command `06h` and locking the registers **[I]**. The module sets no address range. `AmdSpiRomProtectPei` only calls one PEI service and exits; it locks nothing **[V]**.
- `SmiFlash`, `FlashDriverSmm` and `PrepareWhiteListSmm` contain the string "AMD rom armor" **[V]**. Whether ROM Armor is on: **[U]**. If it is, SPI writes from the operating system may be blocked **[I]**.
- Voltage, model and location of the SPI chip: **[U]**. `FlashDriver` supports chips from many vendors, so it does not help to guess. Read the marking on the chip before attaching a programmer; mixing up 3.3 V and 1.8 V can destroy it.

### 4.4 Differences between the three RAM versions **[V]**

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

### 4.5 Important modules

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

### 4.6 `OEMGfxUMASizeDxe`: the EC controls the VRAM size **[V, code read]**

The module's PE32 is the same in all three ROMs (SHA-256 `f9022cd807742ff5811a21e5d41a7c7c74848291f588507f03241831d23c717a`). The addresses below are in the extracted PE32. When DXE runs, the module does the following.

1. It reads EC RAM `0x9F` (low byte) and `0xA0` (high byte) with command `80h` and combines them into a number of MB.
2. At `0x582–0x59B` it computes `(high << 8) + low`. After finding the protocol, it reads token `0x37B1F8CF` at `0x5CB`.
3. If the EC's number is nonzero and differs from the token, it requests a write at `0x5EE`. The success path then calls the protocol at `0x604` (saves the APCB **[I]**), even when the token was not changed. Only the path that requested a write and got no error calls the reset at `0x623`. No separate check of the token read result was found before the comparison at `0x5D5`.

**Risk of a partial write.** The two bytes are read separately. If only one byte was updated before boot, the BIOS may use a wrong combined value. Do not test-write them. `0` skips the change request; it does not restore the old value. The IFR uses u32, and `Auto = 0xFFFFFFFF` cannot be expressed in the EC's u16 pair.

The EC code has no direct DPTR reference to `0x049F`/`0x04A0`, so the value is apparently written by host software (for example AYASpace) **[I]**. The module does not check that the value is valid: writing an odd number may leave the machine unable to boot. Values present in the IFR (MB): 64, 80, 96, 128, 256, 384, 512, 768, 1024, 2048, 3072, 4096, 6144, 8192, 16384 **[V]**.

An EC reset clears these two bytes to 0 (section 5.2) **[V]**. The EC is not reset when only the host restarts **[I]** (the UMA feature needs the value to survive a restart; not tested on the machine), so the value may still apply on the next boot.

**A broken EC can hang the BIOS.** None of the loops that wait on port `66h` in this module (`0x4E4–0x580`) has a timeout **[V]**. If a modified EC does not answer command `80h`, the machine stops here. The module writes `EBh` (waiting for IBF) and `ECh` (waiting for OBF) to port `80h`, which can help with diagnosis.

### 4.7 Setup variables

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

### 4.8 ACPI and the EC

- EC: `\_SB.PCI0.SBRG.EC0`, ports 62h/66h, region `ECF2` of `0xFF` bytes (offsets `0x00–0xFE`). DSDT.aml is the same in all three ROMs **[V]**.
- `_Q0A` AC power change, `_Q0B` battery, `_Q0C`/`_Q0D` lid.
- **Field name conflict [V]**. `EC0._Q0A` writes `SHIP = Zero` when AC is present. `SHIP` is at offset `0x07`, which is also where the EC initializes the build month. A value read at runtime may differ from the month. Do not infer an EC function from a DSDT name alone.
- `BAT0._BIF` returns fake strings: "Li-ion Real Battery", serial "123456789", "Amd Battery".
- The DSDT and SSDTs are the same in all three ROMs **[V]**. At boot the firmware renames some objects, for example `M042` to `Z009`. An SSDT extracted from the ROM calls `EC0.M042`, which the DSDT does not have, but that is not an error. **Do not load a DSDT extracted from the ROM into Windows**: its GNVS address is a placeholder. Patch only the live tables.

### 4.9 Known ACPI faults and patches

The patch bytes are in [patch_acpi.py](tools/patch_acpi.py), the single source for both the loader and the ROM builder. Offsets count within each table of the ROM. Group `ac` has run correctly on a real 32G machine, loaded by the USB loader (user confirmed 2026-12-23). Group `touch`: on the same machine, with Goodix enabled again, 10 boots had no 0x133 and touch worked; **on 2026-12-25 the user reported that 0x133 came back even when booting through the new USB loader, at power-on after a full shutdown**, so the DSDT patch alone is not enough. The loader now also turns off the pin 32 interrupt before opening the operating system; it has run once on the real machine and still needs many more boots. Group `button`: on the same machine, sleepstudy on 2026-12-24 recorded a sleep session that ended with "Power Button" after one press; not yet repeated many times.

| Group | Fault | Patch |
|---|---|---|
| `ac` | `\_SB.ACAD._PSR` is empty but the device is still enabled; `EC0.ADP1` has a correct `_PSR` but its `_STA` returns 0 **[V]**. Windows loses the battery % while charging unless Microsoft AC Adapter is disabled | DSDT `0x7DFF`: `0F`→`00`. `0x82C6`: `_STA`→`XSTA`. Four `Notify` calls at `0x7FF5`, `0x800A`, `0x84EE`, `0x8537`: `ACAD`→`ADP1`. The name `ACAD` stays because `_WAK` writes `ACAD.ACDC` |
| `touch` | `I2CA.TCS1.INTI` writes `0x10041A00` to GPIO register `0x20`, turning on the two interrupt bits `0x1800` that belong to the GPIO driver **[V]** | DSDT `[0x75F9, 0x76FF)`: `INTI`/`INTO` leave those two bits as they are. The space comes from `ASEL`, a method that nothing calls |
| `button` | `GPIO._EVT(0)` only notifies `PWRB` when bit 0 of EC RAM `0xCC` is 1, but no EC code was found that refers to `0x04CC` **[V]** | SSDT `CPMGPIO0` `0x86D`: `7B`→`7D`. Applied only when the FADT flags have both bit 4 and bit 21, to avoid a double press in S3 mode |
| `heartbeat` | `PMF.PMF1` reports a heartbeat period of 60 seconds, but `APMF` function 4 returns no value. Linux calls it forever without `acpi=strict` (see below) | SSDT `CPMPMF` `0x85D`, 9 bytes: `M492 = M493` becomes `M492 = Zero` and three `Noop` |
| `backlight`, `backlight-linux` | `ATIF` function `10h` tells the AMD driver to keep the backlight between 38 and 218 of 255 (see below) | SSDT `CDFAAIG2` `0x1AC9`, 56 bytes: the debug print `M460 ("... Min Input Signal Level ...")` in `AF16` becomes `ATIB = Buffer (0x100) {...}` with our own table and 16 `Noop`. The loader uses `backlight` for Windows and `backlight-linux` for any other system. The values are `BACKLIGHT_WINDOWS` and `BACKLIGHT_LINUX` in `patch_acpi.py`. Two earlier versions ran on the real machine; this one has not |

**Blue screen 0x133 at startup [V, dumps from one machine].** Five minidumps (two on 2026-12-15, then 2026-12-23, 2026-12-24 19:20, 2026-12-25 15:27) all have parameter 1 = 1, crashed 124–126 seconds after power-on, and have the same `amdgpio2.sys` `2.2.0.137` and `msgpioclx.sys`. Disabling the device `GDIX1002` stops the crash.

Sequence of events:

1. Pin 32 already has both interrupt enable bits `0x1800` set in hardware while Windows has not enabled it. Dump of 2026-12-25: list of firing pins = `0x100000000` (bit 32), list of pins Windows enabled = `0x6C4000000106080D`, exactly the 12 pins of `_AEI`, without 32 **[V, dump]**.
2. `AMDGpioQueryActiveInterrupts` (`0x2A41`) `AND`s the two lists and gets 0, so nobody clears the interrupt **[V]**. It keeps firing until Windows enables pin 32.
3. `GoodixTouchDriver` starts, and `msgpioclx` is about to send the request to enable the pin. The sending function (`0x2DFE0`) is in pageable code and crosses the page boundary `0x2E000`. All five dumps stopped at a read fault on this page: error code `10h`, address `msgpioclx+0x2E000` **[V, dump]**.
4. Reading the page needs the disk, but the CPU is busy with the interrupt, so it never finishes and Windows stops after 120 seconds **[I]**. If the page is already in RAM, the pin is enabled at once and the machine runs normally **[I]**. That is why the crash comes and goes, and a few good boots prove nothing.

- **The `touch` patch** only stops `INTI` from setting `0x1800` itself; the patched `INTI`/`INTO` **keep** the two bits as found. `amdgpio2` and `msgpioclx` do not clear unknown pins at startup **[V]**.
- **Pin 32 is already enabled before Windows runs [V, photo of the real machine, 2026-12-25].** The loader read `0xFED81580` = `18043B00` just before opening Windows, and group `touch` had been patched that time. This value means a level interrupt, active low, currently asserted, with bits 11, 12 and 13 all set. It was not written by `INTI` (`10041A00`), nor by `amdgpio2`, because that driver also sets bit 5 for active-low pins **[V]**.
- **Who writes that value: [U].** It is not the BIOS pin table: `$A10` in `AmdCpmOemInitPeim` sets pin 32 = `0x882`, and the function that sets pins (`0x5142` of `AmdCpmInitPeim`) only writes byte 2 and the mux; no module contains the fixed address `0xFED81580` **[V, code read]**. What remains is the chip's default value, the PSP firmware, or code that computes the address at runtime. It apparently happens on every boot **[I]**, but it was measured only once.
- **The fix in the loader (`touch_pin_off`).** Just before opening the operating system, if bit 12 is on, it writes back the value it read `& 0xFFFFE7FF`, the same operation `amdgpio2` uses to turn a pin off (`0x17B7`) **[V]**. On the real machine the value read back was `18042B00`: bit 12 off, bit 11 still on **[V, photo of the real machine]**. That is enough: the interrupt mask function of `amdgpio2` (`0x24FA`) also clears bit 12 and **sets** bit 11 **[V]**. The first loader version wrongly reported `still on` because it checked bit 11 too. It touches only pin 32, only when it recognizes the AS01 EC, and it needs group `touch` patched, otherwise `INTI` turns the pin on again. There have not been enough boots to conclude that 0x133 is gone.
- Booting directly with F7 does not get this fix. Neither does the modified ROM.
- On another 0x133, first check whether the stack goes through `msgpioclx` and `amdgpio2`: 0x133 is a general code and other drivers can cause it too.

**Sleep.** `AMD_PBS_SETUP[0x38] = 0` selects S3, but no table has `_S3` **[V]**. Modern Standby must be enabled in Setup. With it enabled the machine sleeps but the fan keeps running: sleepstudy shows deep idle periods of at most 16 ms, with the APU drawing about 2.9 W **[V, dump]**. The EC stops the fan only when `0x00B0` ≠ 1 (section 5.5). What wakes the CPU: **[U]**.

- Second measurement (2026-12-23, 917 s, on battery, no AYASpace in the process list when collected): 77 % deep idle, but still only about 4–8 ms each time, APU 1.9 W. "System Interrupts" is one of the two biggest CPU users. `HwDripsResidencyInUs` = 2^64−1, meaning Windows has no hardware deep-sleep measurement **[V, dump]**.
- `ACPI\AMDI0009` (PEP) was running the generic `machine.inf` driver, and AMD's `amdmicropep.inf` package was not installed **[V, dump]**. The user installed MicroPEP (chipset package 8.11.26.148), but the fan still ran.
- **After installing MicroPEP (2026-12-24) [V, dump].** `AMDI0009` runs `oem90.inf`. `HwDripsResidencyInUs` is now a valid number and is 0, `DripsTransitions` = 0. A 619 s sleep session names two devices busy 97 % of the time: `XHC0`, because of `Xbox 360 Controller for Windows` on `PRT3` (the built-in gamepad), and `AZAL` (Realtek audio). Both are in the `PEP` constraint list.
- Interrupt recording during sleep: one KMDF interrupt fires steadily about 170 times per second, on a 4 ms beat **[V, dump]**. This looks like the USB gamepad sending reports all the time **[I]**. Next test: disable both the gamepad and Realtek Audio in Device Manager, then sleep. The SoC needs both to be idle, so disabling one is not enough for a conclusion **[I]**.
- **Both disabled (2026-12-24) [V, dump].** The 170-per-second interrupt disappeared, so the gamepad was its source. The fan still ran and `HwDripsResidencyInUs` was still 0. No conclusion yet: during sleep the NVMe drive had about 20–1600 interrupts per second, and `TiWorker.exe` (Windows Update) had used 340 seconds of CPU, apparently the source of the disk activity **[I]**.
- On this machine sleepstudy only has details of blocking devices for sessions longer than 10 minutes (present at 619, 758 and 917 s; absent at 580 s and below) **[V, dump]**. Each measurement must sleep for at least 15 minutes.
- **`AZAL` is the main remaining blocker [V, dump].** With the gamepad disabled, five sleep sessions of 1635–7687 s on 2026-12-24 gave `XHC0` 0 %, `AZAL` 97–99 %, `HwDripsResidencyInUs` = 0, about 2.5 W on battery. Disabling `Realtek(R) Audio` does not let `AZAL` idle. The USB interrupt bursts 3.5 seconds apart do not keep `XHC0` busy.
- **First real deep sleep [V, dump].** After disabling the `AZAL` and `XHC0` controllers with `pnputil`, two sessions of 87 s and 1428 s had `HwDripsResidencyInUs` = 1.1 s and 33.6 s. The fan still ran, but deep sleep was only 2.35 % of the time, split into 352 periods, and the machine drew 7.7 W, so nothing can be concluded about the EC. The log shows Windows rescanning USB during the second session; the reason is **[U]**.
- After `AZAL` was enabled again, the Realtek codec appeared with `SUBSYS_10EC0269` instead of `02F3F300` and got Microsoft's generic `hdaudio.inf` driver **[V, dump]**. The codec apparently lost the configuration the BIOS had loaded, and a restart should bring it back **[I]**. Switching to the generic driver by hand does not work: Windows reinstalls Realtek at once (user report).
- **Realtek's idle time cannot be set through the registry [V, photo of the real machine].** Writing `ConservationIdleTime` and `PerformanceIdleTime` = `0A000000` succeeded, but after `pnputil /restart-device` both went back to `00000000`. A 300 s sleep after that still had 0 deep sleep. Whether the Realtek driver or service overwrites them: **[U]**. According to Microsoft, if these two values are missing or 0, the device does not idle by itself.
- **`AZAL` is one blocker, but not the only one [V, photo of the real machine].** With the `AZAL` controller disabled and the gamepad still disabled: 207 s of sleep, CPU idle for 28 s in 45 periods, 4.4 s of deep sleep, 7.6 W, fan still running. Three sessions with deep sleep give the same ratio, about 0.1 second of deep sleep per CPU idle period (33.6/352, 3.7/40, 4.4/45), so something apparently wakes the chip almost at once **[I]**. Source of the wakes: **[U]**. Because the deep sleep is so short, it is still not known whether the EC stops the fan in S0i3.
- **Alternative: Hibernate.** The firmware has `_S4` **[V]**; `powercfg /a` only says it is not enabled **[V, dump]**. Resuming from Hibernate through the USB loader: not tested. Keep Fast Startup off, because it restores the old kernel session and may skip the freshly patched ACPI tables **[I]**.
- **Realtek is not allowed to idle by itself [V, dump].** A 1169 s session in the afternoon of 2026-12-24: `AZAL` 98 %, deep sleep 0. Both times in Realtek's `PowerSettings` (`6.0.9568.1`) are 0, and `HDAudBus` has a steady interrupt every 0.5 second. Microsoft's generic driver sets 30 seconds on battery. A 207 s session in the same boot with that driver had 3.7 s of deep sleep without disabling any controller, so the zero times are apparently the cause **[I]**.
- **ACPI does not tell the EC about sleep [V].** `UPEP` calls `EC0.UPHK`, but no table defines that method. The EC leaves `0x00B0 = 1` at `0xC99A` when bit 1 of register `0x1604` is 0 (bit 6 of `0x1609` is checked too), apparently `SLP_S3#` and `SLP_S5#` **[I]**. Whether that pin goes low in S0i3 on this board: **[U]**.
- **Windows did not freeze apps during sleep because `dam` was disabled.** `drivers.csv` in all four reports of 2026-12-24 lists `dam` (Desktop Activity Moderator) as `Disabled`, `Stopped` **[V, dump]**. The Windows 11 default is System. According to Microsoft, this component suspends all desktop apps in Modern Standby. That is why games keep running during sleep **[I]**. Who disabled it: **[U]**; `NetBT`, `tcpipreg` and `UCPD` were disabled too, so it may have been a Windows tweaking tool, or Windows was installed while the BIOS still had S3 selected **[I]**. Fix: [freeze_apps.bat](tools/freeze_apps.bat).
- **With `dam` enabled again, apps really are frozen [V, photo of the real machine, 2026-12-25].** FurMark running, on battery: 161 s of sleep, 156 s frozen, the fan got quieter. Music in the browser also stops during sleep (user report). The user had been told to test at level `C` of the old loader (not item `C` of the current menu). On AC power it also shows `PROGRAMS FREEZE` and the fan is quiet (user report). A 3-minute sleep with EC version 6 after enabling `dam`: the fan stopped and the temperature did not jump (user report).
- **Do not trust the W figure of a short sleep.** In the measurements examined, the battery only reports in steps of about 439 mWh (1 % of 43924). One step in 161 s gives exactly 9.8 W, in 207 s exactly 7.6 W. Measuring power needs at least 20 minutes of sleep **[V, recalculated from the reports]**.
- All sleep measurements above were made with `dam` disabled, so it may have contributed to the unexplained wakes **[I]**. Measure again with `dam` enabled before looking further at `AZAL`.
- **To test sleep under heavy load, boot Windows directly with F7**, not through the loader: without `UPHK` the EC keeps its original fan curve.
- Table `CPMMSLPI` is loaded, `MSLPIDIS` is not **[V, dump]**.

**Linux restarts by itself without `acpi=strict`.** Many Slide users report this, and say `acpi=strict` fixes it ([ChimeraOS #892](https://github.com/ChimeraOS/chimeraos/issues/892)). The user of this machine reports the same (2026-12-25).

- `acpi=strict` only turns off ACPICA's slack mode and changes a few checks in `pci_link.c` **[V, kernel 7.4 code read]**. In slack mode, a method without `Return` still returns 0 or the last value.
- All 28 tables of the machine were reviewed; only two differences have an effect while Linux is running:
  1. `ACAD._PSR` is empty: slack always reports no AC power, strict keeps the driver from loading. Group `ac` fixes it.
  2. **The AMD PMF heartbeat.** Table `$AE0` in `AmdCpmPmfBoardPeim` (TE `0x18B0`) has function mask `0x42C3` and period `3Ch` = 60 seconds **[V]**. The mask does not include function 4, but `amd_pmf` only checks for a nonzero period. On each call, `APX4` writes `D6040000h + n` to port `0x80`. Slack: the driver gets a value and schedules the next call, forever. Strict: there is no value, so it stops after the first call **[V, `acpiexec` with the machine's tables, and driver code read]**.
- **It is not proven that the heartbeat causes the restarts [I].** No EC code or SMM trap was found that reacts to port `0x80`; the only trap that was read is `0x2EB`. The code `0x00080800` recorded by the community also appears after a normal restart, so it says nothing about the cause.
- Group `heartbeat` sets the period to 0, so the driver sends no heartbeat. All `APX*` functions only write debug codes to port `0x80` **[V]**, so no feature is lost. The loader patched the machine's tables correctly in QEMU **[V, QEMU]** and on the real machine (`heartbeat fix: active`, 2026-12-28) **[V, real-machine log]**. The Windows PMF driver with a period of 0: **[U]**.
- How to test: boot Ubuntu through the new loader, remove `acpi=strict`, and use it for a few hours. If it still restarts, add `modprobe.blacklist=amd_pmf`: if that fixes it, something else in this driver is involved; if not, the heartbeat is not the cause.

**Linux woke to a black screen with the fan running (user report, 2026-12-25). Fixed in the loader: it keeps PCIe port `GP18` in D0 [V, real machine, 2026-12-28]. The root cause is apparently a fault in the SMU firmware [I].**

Log of 2026-12-28 (Ubuntu, kernel `7.0.0-56`, `acpi=strict`, with the `UPHK` table) **[V, real-machine log]**:

- Step 1 (drivers only) passed 4 times. Step 4 (real sleep, power button wake) has a `START` and no `BACK`. The user had not run steps 2 and 3 yet.
- The script writes `BACK` and calls `sync` as soon as the kernel has finished waking. So either the kernel did not finish waking, or the SSD could no longer be written. It is not only a lost picture. This also rules out the theory that group `button` makes Ubuntu go to sleep a second time.
- The SSD is a MAXIO MAP1602 (`1e4b:1602`). Table `NVME` has `StorageD3Enable` and power resource `P0NV`, so Linux cuts the SSD's power completely during sleep **[V]**. Another Slide user reports that an SSD with the same chip does not come back after sleep ([ayaneo-slide-linux-fixes](https://github.com/jshsakura/ayaneo-slide-linux-fixes)), cause unclear. A dead SSD would explain the missing `BACK`, but not the black screen **[I]**.
- When the FADT enables Modern Standby, `amdgpu` sleeps along the S0ix path. In the BIOS's S3 mode it skips this sleep step **[V, kernel 7.4 code read]**. The community reports of working sleep that state a mode are in S3 mode, so they cannot be compared with this machine.
- Ruled out: the NVMe SMI `0xD1`, because `WD3C` is never 1 **[V]**.
- **Second log (09:14 on 2026-12-28), without `acpi=strict`, `heartbeat fix: active`, new loader from USB [V, real-machine log]:** steps 1 and 2 passed. Step 3 (30 seconds of real sleep, clock wake) has a `START` and no `BACK`. So the fault does not need the power button. Step 2 already went through every driver, the SSD's `P0NV` power off/on and the `_DSM` notifications, so only the real sleep part has never passed; the SSD theory gets weaker. Step 2 lasted only about 1 second because an interrupt was already pending.
- **`UPHK` counters after that hang: `0 2 2 2 1 46 90 47 0 0` [V, real machine].** Order: flag, screen off, standby, low power, wake, temperature at wake, flag at wake, highest temperature, seconds, `0xB9`. Two sleeps (steps 2 and 3), one wake (step 2). So in step 3 Linux **never reached notification 8**, meaning it hung before waking any driver, and `pm_trace` cannot help. These numbers survive the hang, holding the power button, and a restart. Read them with `sudo modprobe ec_sys; sudo od -An -tu1 -j176 -N10 /sys/kernel/debug/ec/ec0/io`. The seconds field is wrong on Linux: `Timer` uses jiffies, which do not run during sleep **[V, code read]**.
- Between notifications 5 and 8, the only thing step 2 does not have is the `s2idle` loop, where the CPU idles and the chip enters S0i3. The commands that tell the SMU about entry and exit (`amd_pmc`) had already worked in step 2 **[V, code read]**.
- **The SMU firmware in this BIOS is 76.18.0** (bytes `00 12 4C 04` at `0x154160` and `0x5E3160`, the same in the three ROMs and the real machine's dump) **[V]**. AMD's [amd-debug-tools](https://pypi.org/project/amd-debug-tools/) warns "Platform may hang resuming" for Phoenix (`0x19`, model `0x74`/`0x78`) with SMU 76.18.0 to 76.60.0, and recommends newer firmware or `pcie_port_pm=off` **[V, tool code read]**. This machine is model `0x74` **[V, log]**. The SMU is in the signed PSP region and cannot be replaced by us. No BIOS newer than 20240606 was found (2026-12-28).
- The `ports` test: writes `d3cold_allowed` = 0 for every device behind a PCIe port, so the ports stay in D0 **[V, code read]**. It differs from `pcie_port_pm=off` in that two empty USB4 ports with `HotPlugSupportInD3` can still sleep, and the SSD keeps its `P0NV` power. If `ports` hangs but `shallow` does not, try exactly `pcie_port_pm=off` before ruling this direction out.
- **`ports` result [V, real machine, 2026-12-28]:** the user typed the command by hand, not through the script; with the same `rtcwake -m freeze -s 30`, it slept and woke 3 times out of 3, `last_hw_sleep` = 29963500, 29991912, 29352019 µs, meaning the chip was in S0i3 almost the whole time. Without keeping the ports awake, both logged real sleeps had hung. The test changed two things at once (ports in D0, devices never losing power, including the SSD), so it does not show which one matters; it fits AMD's warning about PCIe ports. `shallow` no longer needs testing.
- **The fix on the Linux side (the user does not want it and wants the fix in the loader):** the file `/etc/udev/rules.d/99-as01-sleep.rules`, one line: `ACTION=="add", SUBSYSTEM=="pci", KERNEL!="0000:00:*", ATTR{d3cold_allowed}="0"`. No boot parameter needed. Every Linux installation needs it once. This rule, a long sleep and a power button wake with it: not tested on the real machine. Older versions of `linux_sleep.sh` set `d3cold_allowed` back to 1 (for everything or only the SSD), which cancels the rule until the next restart.
- The `shallow` test: unbinds the `amd_pmc` driver, the method the kernel's `Documentation/arch/x86/amd-debugging.rst` recommends for hangs on entering or leaving sleep. `_DSM` and `UPHK` still run, so the fan still stops.
- **The fix in the loader: keep `GP18` in D0.** On 2026-12-28, after the user got loader `7a28051b…`: `rtcwake -m freeze -s 30` slept and woke 3 times out of 3, `last_hw_sleep` = 30090789, 24564178, 30103240 µs **[V, real machine, user report]**. A later sleep of more than 5 minutes also woke, `last_hw_sleep` = 391941466 µs (the user had been told to wake it with the power button), and the fan was off during sleep (user report). The table was loaded (`GP18` is in `/proc/acpi/wakeup`) and the SSD's `d3cold_allowed` = 1, so the udev rule was not in effect **[V, real machine, user report]**. So keeping only `GP18` awake is enough; the SSD may still lose power. The table [gp18.asl](tools/acpifix/gp18.asl) adds three objects to `\_SB.PCI0.GP18` (`00:08.2`, above `1022:1502`):
  - Why this port: the kernel has `quirk_tuxeo_rp_d3` (`arch/x86/pci/fixup.c`), which keeps exactly the port above `1022:1502` in D0 to avoid a hang when waking from s2idle, on a TUXEDO laptop with "a specific old BIOS". In the [patch's mail thread](https://lkml.iu.edu/hypermail/linux/kernel/2412.1/03629.html), that machine's chip is family 19h model 74h, the same kind as the Slide. The quirk only matches that TUXEDO machine, so it does not run here. Port `00:08.3` already has another quirk (`disabling D3cold for suspend` in the log).
  - `_S0W` = 0 is the deepest sleep level allowed. Linux only considers it when the port has `_PS0` and a valid `_PRW` **[V, code read]**. `_PRW` = `{8, 4}`, the same as `GPP1`, so no extra GPE is enabled. Do not use GPE `0x10`: Linux would stop enabling the BIOS's `_E10` by itself **[V, code read]**.
  - Checked: loading it with the machine's 27 real tables in `acpiexec` gave no new errors **[V]**. On Linux 7.3.9 in QEMU, with a table of the same content attached to a network card at `00:08.2`: without the table it sleeps in `D3hot`, with it `D0`, and without `_PRW` it is `D3hot` again **[V, QEMU]**. That was an ordinary device, not a port, because QEMU's PCIe ports have no D3.
  - Windows does not get this table. The loader removes it if opening Linux was tried earlier in the same power-on **[V, QEMU]**.
  - Check on Linux: `grep GP18 /proc/acpi/wakeup` must print one line. Before testing, remove the udev rule above, otherwise you cannot tell which one works.
  - If it still hangs, test the ports one at a time: write `0` to `d3cold_allowed` of the devices directly below one port, then `rtcwake -m freeze -s 30`.
- **Fallback, not implemented:** the loader changes the `_HID` `AMDI0009` of `PEP` when it opens a system other than Windows: `amd_pmc` does not load, while the `_CID` `PNP0D80` keeps `_DSM` **[I]**. This loses deep sleep and uses more battery; another Slide user measured about 1.9 W in sleep without S0i3.
- The other Slide users who report working sleep and wake on Linux do not have the `AMDI0009` device (BIOS in S3 mode), so their chip does not enter S0i3.
- For comparison when needed: boot Ubuntu directly with F7. In that F7 test it is normal for the fan not to stop during sleep.

**The loader on the internal drive is an old version.** The boot at 08:20 on 2026-12-28 had no USB drive but still had the `UPHK` table, and the script reported `heartbeat fix: NOT active` **[V, real-machine log]**. So a loader was installed on the internal drive, apparently before group `heartbeat` existed **[I]**. Run the install script again from the new USB kit, and remove `acpi=strict` only when `log` reports `active`.

**On Linux the gamepad disconnects and reconnects about every 1.2 seconds** (`usb 1-3`, `045e:028e`), in both boots in the log **[V, real-machine log]**. Cause: **[U]**.

**The lowest and highest screen brightness look almost the same, on both Windows and Linux (user report, 2026-12-28).**

- Cause: `AF16` copies its answer from table `$A80` in `AmdCpmOemInitPeim` (TE file offset `0x42B8`, data at `+0xD4`): `19 00 00 00 00 50 32 26 DA 06`, then 6 curve points. That is default 80 % on AC and 50 % on battery, lowest level `26h` = 38, highest `DAh` = 218 **[V]**. It looks like AMD sample data that was never adjusted for this panel **[I]**.
- The table in use is `CDFAAIG2`, in all five Windows reports and in the Linux log **[V, dump]**. Linux logged `Using custom brightness curve`, so it does use this answer **[V, real-machine log]**.
- **Real-machine results in Windows [user report, 2026-12-28].** Version 1 (lowest level 12, no curve): the lowest setting is not dark enough, and 50 to 100 % hardly changes. Version 2 (lowest level 3, level = percentage to the power 1.8): 0 % is too dark, about 10 % (level 6) is right as the darkest setting, and the screen only gets clearly darker from 50 % (level 65) down. It is the same on AC and on battery.
- **So the Windows driver uses this table**, both the lowest level and the curve: without the curve, 10 % of version 2 would be level 24, brighter than the 12 that was not dark enough **[I]**.
- **The panel apparently gets hardly brighter above level 65 or so [I]:** levels 65 and 218 looked almost the same, although the PWM differs 3.3 times. This also explains the stock fault, because the vendor's range starts at 38. Nobody has measured the light. A light meter reading at a few levels would settle it.
- **Current version (3):** each 10 % of the slider multiplies the level by 1.33, from 6 at 0 % to 78 at 90 %; the last 10 % goes up to 218. Levels at 0, 10, ... 100 %: 6, 8, 11, 14, 19, 25, 33, 44, 59, 78, 218.
- **The two drivers read the points differently, so each system gets its own table.** AMD's power module (`modules/power/power.c`, `initialize_backlight_caps`) takes a point as "slider percentage → level" and interpolates. Its commit `4cef2ac4c795` says that "Other OS supported by DC" uses this module, apparently Windows **[I]**; the Linux kernel has the file since 7.2. Linux 7.0 (`convert_custom_brightness`) computes `level × percentage(level) / 101`, keeps the last percentage above the last point, and adds the lowest level twice **[V, code read]**. The Linux table has lowest level 3 for that reason, and gives the same light as the Windows table **[V, driver code recalculated; not measured]**.
- The power module ignores the curve unless the percentages rise from 1 to 99 and the levels rise strictly between lowest and highest **[V, code read]**. The Linux table breaks this rule on purpose (last signal 255), so a newer Linux with that module falls back to AMD's own quadratic curve from 3 to 218 instead of misreading it. `test_backlight_range` checks both tables.
- The loader patches once per power-on. If one system fails to load and the user then opens one of the other kind, it keeps the first one's curve: usable, only less even. The choice between the two tables was tested with the real loader file and the machine's table **[V, QEMU]**.
- 218 was left alone: the reason for the vendor's limit is **[U]**. The vendor's release note mentions a fixed flicker at low brightness, and 38 may be part of that fix **[I]**. If the screen flickers at the lowest setting, raise the lowest level in both tables. AMD's driver sets a floor of 1 % (`0x28F`, level 2.6) for its own dimming **[V, code read]**.
- Windows apparently sets the brightness through the AMD driver, not through ACPI `_BCM`: `LCD._BCL` in the DSDT lists only 10 to 80 %, but the sleepstudy reports show time spent at 0–4 % **[V, dump]**, a level that list does not have **[I]**. So `_BCL` was not changed.
- Check on Linux: `cat /sys/class/backlight/amdgpu_bl1/max_brightness` should be 55255 with versions 2 and 3, and 46260 without the patch. These numbers are calculated.

**Loader** [acpifix](tools/acpifix/acpifix.c), shown on screen as "Frog's OS Loader For AS01". It patches the live ACPI tables in RAM and then opens the chosen operating system, so the patches apply to every system opened through it. If a group does not match, it skips that group and still opens the operating system. It writes no files and no SPI. Only items `D` and `E`, opening a system whose signature was refused, and choosing a different system from last time write UEFI variables. The previous version, run from USB with levels `0`, `A`–`E`, ran on the real machine. The current version opened Windows from USB on the real machine and got a 0x133 that time (user report, 2026-12-25); the pin 32 interrupt fix was added after that and has also run on the real machine **[V, photo of the real machine]**. The screen rotates the right way.

- **Build:** `tools/acpifix/build.sh` creates `out/usb`. Copy everything in it to the root of a FAT32 (MBR) USB drive, or run an install script from there. `font.bin` is made by [make_font.py](tools/acpifix/make_font.py) from Ubuntu's `unicode.pf2`, the font Ubuntu's GRUB uses: GNU Unifont 8×16, which the Ubuntu package lists as GPL-2+ **[V]**. Memtest86+ is downloaded and its hash is checked. `EXTRA=-DEC_MODEL` builds a version with a fake EC for virtual machines: do not put it on a real machine.
- **Menu:** a list of operating systems, `Tab` moves down to Tools: `A` Memtest, `B` flash the stock EC, `C` flash the modified EC, `D` fix signature errors, `E` restart into Setup (the standard `OsIndications` variable; the ROM contains this string **[V]**). `R` rescans all drives. The menu highlights the system chosen last time and **opens it by itself after 5 seconds** (`TIMEOUT`; user request, 2026-12-28, which replaces the request of 2026-12-25 to have no countdown). Any key stops the countdown, and it runs only once per start of the loader. If no system was chosen yet, or its drive is missing, the menu waits for the user. If the system does not load, the loader shows the error and does not try again by itself. A tool never starts by itself. Opening waits for the EC check to finish, so it can take a few seconds longer. These cases were tested in QEMU **[V, QEMU]**, not on the real machine.
- **Remembering the chosen system:** the variable `FrogLastSystem` (NV and BS) stores the partition and the file path, not an index. It is written only when the user picks a system in the menu, that system loads, and it differs from last time. Choosing a tool or booting from F7 writes nothing. If that system's drive is missing, the first entry is highlighted and the choice is still remembered. These cases were tested in QEMU **[V, QEMU]**. On the real machine the menu highlights the system chosen last time (user report, 2026-12-28).
- **The old name "Frog's Bootloader"** only remains in the loader's `MARK` string and in a comment in the EC flash script; neither is shown on screen. Do not change `MARK`: the loader recognizes other versions of itself by this string. Up to 2026-12-25 the user only ran the loader from USB and had not installed it on the internal drive (user report). The loader found on the internal drive on 2026-12-28 was installed after that, so it apparently already has the new name **[I]**, and the install scripts do not need to recognize the old one.
- **Finding operating systems:** `bootmgfw.efi` and the boot loaders in the `LOADERS` list, in every `\EFI` folder on every drive, including the drive that holds the loader. The displayed name comes from the folder name; `\EFI\AS01\names.txt` renames it with a line `folder=Name`. `\EFI\BOOT\BOOTX64.EFI` is listed too, unless its content is identical to a system already found on that drive or it is the loader itself. Limine may be there.
- **Patching:** always applies `ac`, `touch`, `button`, `heartbeat` and one of the two `backlight` tables. Adds the `UPHK` table ([uphk.asl](tools/acpifix/uphk.asl)) only when it recognizes EC version 5 or 6. That table only writes the EC RAM flag `0xB0` and counters (section 5.10). When it opens a system other than Windows it adds the `GP18D0` table ([gp18.asl](tools/acpifix/gp18.asl)), whatever the EC. The loader recognizes Windows by the path `bootmgfw.efi`.
- **Recognizing the EC:** both images report `0.1B.1`. The loader sets the flag `0xB0` = `5Ah`, waits up to 10 seconds for `0xB9` to become nonzero, then clears the flag. Only EC versions 5 and 6 write this byte. The fan stops for about 1 second during this **[I]**. EC versions 1 to 4 show as "Original EC".
- **Linux and `UPHK`:** according to `drivers/acpi/x86/s2idle.c`, Linux calls `_DSM` with revision 0. The DSDT returns mask `03h` for AMD's UUID, so only Microsoft's UUID is used: sleep is 3, 7, 5; wake is 6, 8, 4 **[V, code read]**. `acpiexec` gives the right result **[V]**.
- **Screen:** `ScreenRotation` removes the rotation when leaving Setup (AMITSE's BeforeBoot event, GUID `3677770F-EFB2-43B2-B8AE-B302E9604882`) **[V, code read]**. Boot programs see the portrait 1080×1920 panel, so the loader rotates by itself according to `ScreenRotationPolicy` and draws its own text, each font dot as 2×2 pixels (`SCALE` in `acpifix.c`). This font has only been seen in QEMU **[V, QEMU]**. The rotation direction is correct on the real machine **[V, photo of the real machine]**.
- **Secure Boot:** the install scripts sign `loader.efi` and `memtest.efi`. Linux uses the `sbctl` key, or `sbsign` with a new key. Windows creates a key that cannot be exported. If the key is not in `db` while Secure Boot is on, the script does not install; it only copies `AS01.cer` and prints the `Append` steps for the BIOS. **The vendor's shell and `ifu.efi` are not signed:** a shell with a trusted signature could open any file. So Secure Boot must be off when flashing the EC.
- **Running from USB with Secure Boot:** `build.sh` signs `BOOTX64.EFI` and `memtest.efi` when there is a key in `~/.config/frogs-os-loader` on the build machine (`db.key`, `db.pem`, created 2026-12-25, CN "Frog's OS Loader key"), and copies the certificate to `EFI/AS01/AS01.cer`, SHA-256 `b5be101cf8bd253421beadda7e71064110ab71ddf0c8c1bb0a63959eeb81972d`. Without the key, or when built with `EXTRA`, it does not sign. **Do not create the key again**: it would have to be enrolled again. Do not commit the key. Tested in QEMU with this certificate in `db`: the signed version runs, the unsigned one is refused **[V, QEMU]**. Not enrolled on the real machine yet.
- **Enrolling in the BIOS [V, Setup IFR and strings read]:** Security > Secure Boot > `Secure Boot Mode` = Custom > Key Management > `Authorized Signatures (db)` > `Append`. The BIOS asks `Press 'Yes' to load factory default ... or 'No' to load it from a file on external media`: choose **No**. **Do not choose `Update` or `Delete`**: `Update` apparently replaces the whole `db` **[I]**. The same page has `Export Secure Boot variables` for a backup and `Enroll Efi Image` to add the hash of one file.
- **Item `D`:** tries `LoadImage` on each system and asks for `Y` for each refused file. A file is accepted by its exact SHA-256, stored in the variable `FrogAllowedFiles`, which has only the NV and BS attributes, so the operating system cannot write it; the loader ignores the variable if its attributes are different. The loader hooks `Security2` and always asks the firmware first. After that system is updated, it must be allowed again. This loosens Secure Boot for exactly those files. A file refused while a system is opening, including a kernel that the system's boot loader loads with `LoadImage`, is remembered across a restart in the variable `FrogRefusedFiles` (also NV and BS) so that `D` can ask about it. When it finishes, `D` restarts the machine, because the test loads change the TPM measurements.
- **Limits of `D`:** `shim` and GRUB check kernels in their own way, not through `Security2`. The errors `bad shim signature` and `prohibited by secure boot policy` must be fixed with MOK or by signing the kernel again **[I]**.
- **Item `D` and the F7 menu:** for an allowed system, `D` changes its `Boot####` entry to go through the loader, or adds a new entry if there is none. The old entry is kept unchanged inside the new one. In `D`, press `X` to forget all files and restore the old entries. Press `X` before uninstalling the loader; the uninstall script stops if such entries remain. Whether the real BIOS keeps these entries: **[U]**.
- **Tested in QEMU with Secure Boot on [V, QEMU]:** booting a signed system; refusing an unsigned one; allowing it with `D`, then booting it from the menu and from its `Boot####` entry; a boot loader stuck on an unsigned kernel, fixed with `D` after a restart; `E` into the virtual firmware's Setup; ignoring a forged list from the operating system; `X` restoring the old entry byte for byte. The operating systems in these tests were all fake boot files. No real Windows or Linux was used in them.
- **Flashing the EC (`B`, `C`):** the loader checks the file's CRC32, the EC version, AC power, a battery level of at least 50 %, and that the fan is in automatic mode, then requires typing `FLASH`. It does not block on temperature (user request). The vendor's shell and `ifu` in `\EFI\AS01\ecflash` read the EC first and compare it with the two allowed images (`EXPECT1.bin`, `EXPECT2.bin`); if neither matches, it stops. This method flashed successfully on the real machine with the previous loader (2026-12-24 and 2026-12-25).
- The vendor's shell reports `mm: Invalid data width` for `mm 66 DD -w 1 -io` **[V, QEMU]**, even when writing ordinary RAM. The EC sets `0x009F = 4Fh` by itself at startup, so this has no effect.
- The old loader had an item `F` that stopped the fan for 10 seconds; it ran on the real machine (2026-12-24) and the fan stopped completely (the user listened).
- Booting through the loader changes the TPM measurements, so BitLocker may ask for the recovery key, and ask again when switching between the two ways to open Windows (loader and F7) **[I]**. Save the key first.

**Modified ROM:** `tools/build_bios_acpi.py` takes a dump or a 32G ROM and writes only into `as01-dump-*/`. By default it applies all six groups: `ac`, `touch`, `button`, `heartbeat`, `backlight` (the Windows table) and `signal`. The loader is still needed to turn off the pin 32 interrupt (`touch_pin_off`), to add the `GP18D0` table when opening Linux, and to flash the EC: the modified ROM has none of these. **Do not flash it:** the image breaks the capsule signature, the main FV has no backup copy, and there is no way back yet.

- `signal` is only for the ROM (`ROM_GROUPS` in `patch_acpi.py`); it is not in `GROUPS` because the loader counts its menu by `GROUPS`. DSDT `[0x8244, 0x827D)`, 57 bytes: `EC0.SECC`, `ECMD` and `ECWT` are called by nothing in the ROM or in the live tables **[V, dump]**, and are replaced by a `Field` for EC RAM `0xB0` and the method `UPHK`: 5 and 7 set the flag `5Ah`; 4 and 8 clear it; 0, 3 and 6 leave it. There are no `Last standby` counters.
- Image built from the dump of 2026-12-23, before group `heartbeat` existed (the old command matches `ac touch button signal`): `as01-dump-acpi/bios-4fix-DO-NOT-FLASH.rom`, SHA-256 `e5dada4d8f05b9bc27a24a00fd4406a4c65a821f3e100213183db7e190a3afc4`, input `87da53681c598dc820c54d864da1772569eb46cd38b60c924ab1bc8f3b2f1d7d`. Every byte outside `[0x10D25F0, 0x12523E4)` is unchanged, the UEFIExtract messages match the input image, the two disassembled tables differ only at the patched places, and the patched DSDT runs correctly in `acpiexec` **[V]**.
- **Do not use this image for a real flash.** That dump has `AMD_PBS_SETUP[0x38]` = 0, meaning it was taken before Modern Standby was enabled **[V, dump]**. Writing the whole image would lose the sleep setting and return the fTPM to an old state. Take a new dump and build again, and write only the blocks `[0x10D0000, 0x1260000)`.
- `button` in the ROM does not check the FADT as the loader does. If Setup goes back to defaults (S3), Modern Standby must be enabled again.
- The loader does not add `UPHK` when the DSDT already has it **[V, QEMU]**. With a patched BIOS, **levels `D` and `E` of the old loader must not be used** in versions older than `6718d456…` (they are not items `D` and `E` of the current menu): the method would be declared twice.
- **Does the BIOS check this region itself?** No SHA-1/256/384/512 of the main FV, the compressed file or nearby ranges was found in the ROM or in 1853 decompressed parts **[V]**. The BIOS entry of type `62h` points to `0x1A02000` and `0x1D02000` and does not include the main FV **[V]**. A dump has an invalid capsule signature and the machine still boots (section 4.3). So the image would apparently boot **[I]**. The TCG modules in PEI refer to the size of the main FV, so the TPM measurements will change and BitLocker may ask for its key **[I]**.

---

## 5. EC

### 5.1 File layout **[V]**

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

### 5.2 Main flow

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

### 5.3 Communication with the host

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

### 5.4 EC RAM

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

### 5.5 Fan

Flow `0x0FA2 → 0xA28A → 0xA2B4 (LJMP) → 0xA5D4`. Priority of writes to XDATA `0x1804` according to the code **[V]**. T is the EC RAM byte `0x6B`, in °C **[I]**. Use the first matching row.

| Condition | PWM |
|---|---|
| XDATA 0x91C8 = A5h | returns at once, does not write PWM |
| XDATA 0x00B0 ≠ 1 | 0 |
| ACPI mode off | 0x80 |
| T ≤ 50 °C | 0x4D (77) |
| 51–69 °C | `(9·T + 0x8B) & 0xFF`, which is 86 to 248 |
| T ≥ 70 °C | 0xFF |

- **Thermal safety.** The A5h branch also skips the high-temperature handling and the machine state. The mapping of flag `0x91C8` to host `0xD1C8` is confirmed on the real machine (section 5.10) **[V]**. HandheldCompanion declares `0xD1C8 = A5h` and PWM at `0x1804` for the Slide ([CEii](https://github.com/Valkirie/HandheldCompanion/blob/main/HandheldCompanion/Devices/AYANEO/AYANEODeviceCEii.cs)), and writing `0x1804` = 0 stopped the fan completely (section 5.10), so `0x1804` is the main fan **[V]**. Do not write `0x1804` or turn on manual mode from the host (rule 9): if the software hangs, nothing returns the fan to automatic.
- **There is no automatic return path.** `0xA5D4` is the only place that loads address `0x91C8`. No code was found that clears the flag when the host hangs; only an EC reset clears it **[V, in the code traversed]**. While the flag is A5h, the PWM keeps its last value even as the temperature rises.
- **Sensor reading.** At `0xA683` the EC clears `0x9300`, calls `0x1769`, then copies this byte to `0x046B` without checking the status at the call site. If the transaction fails and the buffer is still 0, then T = 0 and PWM = 77, so **the fan runs slowly when the sensor is lost** **[I]**. In simulations, check T = 0, 50, 51, 69, 70, 255 and both flag values.
- The address `0x1804` also appears in 5 places outside the traversed code (file offsets 0xA476, 0xA579, 0xCAD0, 0xCB6B, 0xCB8B). No instruction or pointer leading to them was found; it is not proven that this is dead code.
- 0xA57E (PWM 0x1803) and 0xA62D (PWM 0x1807) follow ECRAM 0x70; which parts they drive: **[U]**.
- `0xA28A` reads `0x181F/0x181E`, calls `0xA47D`, then writes the result high byte first at `0x0476/0x0477`. The GPIO table sets GPD6 and GPD7 (`0x162E`, `0x162F`) as inputs **[V]**, so the EC apparently cannot count the fan speed and the RPM is always 0 **[I]**.

### 5.6 Charging and bypass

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

### 5.7 LED

Function 0xB018. When XDATA `0x9187 == 0xA5` (host 0xD187 **[I]**), the EC leaves automatic mode and only follows the host's requests. There are four groups, each with 22 bytes (registers `00h–15h`) and a trigger byte. Write 1 to start; the EC clears it to 0 when done **[V]**:

| Data (XDATA) | Trigger byte | Function | Direction | Used by the Linux driver |
|---|---|---|---|---|
| 0x9150–0x9165 | 0x9166 | 0xB51C | reads from the LED chip into XDATA | no |
| 0x9170–0x9185 | 0x9186 | 0xB54E | writes to the LED chip | right LEDs |
| 0x9190–0x91A5 | 0x91A6 | 0xB580 | reads from the LED chip into XDATA | no |
| 0x91B0–0x91C5 | 0x91C6 | 0xB5B2 | writes to the LED chip | left LEDs |

Each time a write group is triggered, the EC sends all 22 bytes, including bytes the host has not set (0 after an EC reset).

In automatic mode, the LEDs follow AC power and the battery level (thresholds 16 % and 97 %).

### 5.8 The EC writes its own flash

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

### 5.9 EC dump from a real machine **[V, dump]**

Read on 2026-12-23 with `dump_ec.nsh`, twice, 131072 bytes each, same SHA-256:

`a2a67cb698a17a9f75ae88e483ecce00488da3b70dc99ffe51cbb78627ec8887`

- **It differs from the vendor file in exactly one byte:** `0x4D`, `7Fh` to `00h`. Changing this byte in a copy of the vendor file gives exactly the hash above. The machine's EC runs the vendor's version and was not modified.
- `0x4D = 00h` matches the startup write path in section 5.8. The EC apparently wrote this byte itself on the first startup after flashing **[I]**.
- `0x1B000–0x1FFFF` is all FFh: there is no `CRA:` record. The EC has apparently saved no crash dump since it was last flashed **[I]**.
- This EC dump contains no serial number or private data of the machine, unlike a BIOS dump.
- The two files were written 16 seconds apart, including the wait for a key press. One read takes no more than 16 seconds.

**How to use it.** If another machine's EC dump gives exactly the hash above, it does not need to be analyzed again. Use the **vendor file** as the base for patching and for reflashing, and keep `7Fh` at `0x4D`; the EC changes it by itself. After flashing a modified version and starting it, a new dump should differ from the flashed file only at `0x4D`, and in `0x1B000–0x1FFFF` if there is a crash dump.

### 5.10 EC patch that stops the fan during sleep (flashed on a real machine)

The image is built from the vendor file with `build_ec_sleepfan.py`. The EC does not depend on the RAM version.

| Version | Contents | SHA-256 | Status |
|---|---|---|---|
| 1 | stops the fan as soon as the machine sleeps, if below 60 degrees | `ffe32b804152411f815d9aeef253a59a29df40d4d0438281ec47353caffac19b` | flashed on the real machine 2026-12-24, the fan stops during sleep at level `E` of the old loader (user confirmed) |
| 2 | in sleep, waits until cool before stopping the fan, plus the low-battery fan fix | `ddca25105256a79e8b4bcbc2e7ded0032150ab845145a3b51be35c9c339393f0` (16-bit sum `0xF205`) | flashed on the real machine 2026-12-24, it powered on and entered Windows normally (user report). Waiting until cool during sleep and the low-battery fix: not tested |
| 3 | stops the fan as soon as the machine sleeps if below 60 degrees, no waiting, keeps the low-battery fix | `38e7d9ebbec1cf63682cde45a015749d0eb671d867ca6e346cd8155cdf76d200` (16-bit sum `0xF9FB`) | flashed on the real machine 2026-12-25, it powered on normally (user report). The fan does **not** stop during sleep, even when the machine is cool (user report) |
| 4 | like version 1 but without any temperature check; the EC clears the flag itself when the machine powers off or restarts; keeps the low-battery fix | `becca3d34aeb6bc4ddd629778491495fc8612a15bf9051d6019f83dfe3396810` (16-bit sum `0x015E`) | built at the user's request 2026-12-25. Not flashed, replaced by version 5 |
| 5 | like version 4, but checks the sleep flag **before** the original fan function, so the manual flag `0x91C8` cannot block it. Restores the fan speed on wake | `4602c84cc67f1f9ae9f457a03c7c9916d4cdc4be7da74375bc5107a47e9230fa` (16-bit sum `0xEFB7`) | flashed on the real machine 2026-12-25. The fan stops during sleep (user report). **Sleeping with FurMark still running: 112 degrees at wake, after 173 seconds.** Not considered final, replaced by version 6 |
| 6 | like version 5, plus an emergency level: if the chip reaches 90 degrees during sleep, the fan runs at full speed until it is below 75 | `de17526efafd9d4ab6113d0cc7e30bfb44a68fba472ba9f181c643de1b1add5e` (16-bit sum `0xDFCA`) | **version in use.** Flashed on the real machine 2026-12-25, it powered on normally. 3 minutes of sleep: the fan stopped and the temperature did not jump (user report, no `Last standby` numbers yet) |

| Offset | Old | New | Reason |
|---|---|---|---|
| `0xA2B4` | `02 A5 D4` | `02 FC EE` | versions 5 and 6: the fan task jumps to the new code first, then to the original fan function. Versions 1 to 4 patch `0xA5DC` (`12 A6 B4` to `12 FC EE`), which comes after the `0x91C8` check |
| `[0xFCEE, 0xFD4D)` | FFh | 95 bytes | version 6: 87 bytes that handle the fan during sleep, 8 bytes at `0xFD45` that clear the flag. Version 5 uses 57 bytes (`HELPER_V5`) and `0xFD27` |
| `0xC464` | `12 FB 7C` | `12 FD 45` | version 6 (version 5: `12 FD 27`): clears the flag, then calls `0xFB7C` as before |
| `0xA019` | `40 02` | `00 00` | versions 2 to 6: do not change the PWM configuration when the battery is low |

**Fan fault when the battery is at 15 % or below.** Source: [ayaneo-slide-fan-fix](https://github.com/cpmetz/ayaneo-slide-fan-fix), which uses the same EC file. Checked against the code here:

- `0x9FFC` calls `0x9FC2` when `0x1609` bit 4 = 0 (apparently AC not connected **[I]**), `0x00B0` = 1, ACPI mode is on and XDATA `0x050F` ≤ 15. `0xA05B` writes `0x180B = 0Eh`, `0x180C = 0`, while the initialization table sets `0Fh` and `02h`. No code was found that writes them back **[V]**.
- This code apparently blinks a low-battery light on pin A1 with PWM1 (`0x1853–0x1855`), but `0x180B/0x180C` are shared with the fan's PWM **[I]**. The repo above reports that the fan stops, or jumps between 0 and 100 %, until the EC is reset. Not reproduced on the user's machine.
- Versions 2 to 6 remove this branch, so pin A1 is handled as if the battery were above 15 %. The LEDs in section 5.7 do not change. Applying only these two bytes to the vendor file gives exactly the hash that repo publishes **[V]**.
- The repo says that holding the power button for 20 seconds with the machine off resets the EC. Not verified here.

- The flag is EC RAM `0xB0` = `5Ah`, set by `UPHK` on notification 7 (entering standby, after 3, which is screen off) or 5 (entering low power), and cleared on 4 or 8. Notification 6 leaves the flag alone. On 2026-12-25, a loader that set the flag only on 5 did not stop the fan on the real machine with EC version 3 and the gamepad enabled (user report). Windows apparently does not send 5 while a device is busy **[I]**; there are no counters to confirm it. No `MOV DPTR` to `0x04B0–0x04B8` was found, and the DSDT does not declare these bytes **[V]**. Whether other software uses them: **[U]**.
- **Version 5 rule**: when the flag is `5Ah`, every run of the fan task sets `0x1804` = 0, **whatever the temperature or the manual flag `0x91C8`**. The old speed is kept in XDATA `0x04B9` and written back once on wake, because the original function does not touch the PWM in manual mode. If an app still runs a heavy load during sleep, only the APU's own protection is left.
- **Version 6 rule** (user agreed 2026-12-25): like version 5, but when `0x046B` is 90 or more it sets `0x1804` = `FFh` and holds it until below 75. It writes `0x1804` directly and does not call the original function, because that function exits at once when `0x91C8` = A5h. The "emergency running" state is `0x1804` ≠ 0 and `0x04B9` ≠ 0, so no new byte is needed. If the chip is at 75–89 degrees when sleep starts, the fan still stops at once: the user does not want to wait for it to cool, so **do not add a lower limit on your own**. The levels 90 and 75 (`HOT`, `COOL`) were our choice. If the sensor fails and returns 0, there is no protection. The temperature task runs more often than the fan task; the fan task apparently runs about once per second **[I]**. The emergency branch has only been checked in simulation; it is not known whether it has ever run on the real machine.
- **The EC clears the flag itself** when `0x00B0` is not 1, and in `0xC462`. That function also clears ACPI mode (`0x00D0` bit 7) and runs from `0x0DB1` when `0x00F5` goes 1 → 2 → 3 at `0x0595–0x05B2` **[V]**, apparently the host's reset pulse **[I]**. Purpose: if Windows hangs during sleep, the fan is not left off in the next session.
- **Division of work (user request 2026-12-25):** all fan faults are fixed in the EC, not patched by the loader. The loader only tells the EC that the OS is sleeping, because the original ACPI tables do not.
- **Measurements with version 5 (2026-12-25) [V, user read from the screen]:** screen off 5, standby 4, low power 5, wake 4, at wake 112, flag at wake 90, highest 112, asleep 173 s. The sleep signal and the EC worked correctly; the fan was off while the GPU was still running. `highest` is only sampled on notifications, so the real peak may be higher. The app was still running because `dam` was disabled (section 4.9).
- Version 3 rule: stops the fan when `0x046B` is 1 to 59 and `0x0470` is below 60, otherwise runs the original curve.
- **Why version 3 did not stop the fan: [U].** `Last standby` on the real machine (EC version 3, loader setting the flag on 7 or 5): flag 0, screen off 10, standby 11, low power 9, wake 11, at wake 40 / 0, highest 56 **[V, user read from the screen]**. So the signal arrived and the measured temperature was below 60. According to the code, three possibilities remain: flag `0x91C8` = A5h set by software such as AYASpace; `0x046B` = 0 in the middle of the sleep; or notification 8 clearing the flag early. Version 5 handles the first two.
- `Last standby` in the new loader also shows `flag at wake` (90 is correct, 0 means the EC cleared the flag partway) and `asleep` (seconds from the last notification 7 to 8, at most 255). If `asleep` is much shorter than the real time, 8 arrived early.
- `_DSM` with Microsoft's UUID returns mask `F9 01`, so it includes notification 4 **[V]**. It is not known whether Windows really calls 4 on the machine, so 4 alone is not used to clear the flag.
- `0xA683` reads SMBus `0x98`, command `01h` **[V]**, which matches the SB-TSI sensor in AMD APUs, meaning the die temperature **[I]**. So the level 60 may be too low, and the sensor may not answer while the chip is in deep sleep **[I]**.
- The flasher in item `C` accepts EC version 5 and the stock EC; item `B` accepts versions 6 and 5.
- **Version 2 temperature rule**, using `0x046B` when the flag is `5Ah`: below 45 it stops the fan; from 60 it runs the original curve; from 45 to 59 it keeps the previous state. So if the machine is hot when sleep starts, the fan keeps running until it cools. If the sensor returns 0, or `0x0470` is 60 or more, the fan runs. The levels 45 and 60 were our choice, not the vendor's.
- The loader only reads `0x04B9`. No use of this byte was found in the original EC code or the DSDT.
- PWM `0x1803` and `0x1807` are unchanged. With the flag off, the three fan functions give the same result as the vendor version at every simulated temperature **[V, 8051 simulation]**.
- Version 1: if the sensor fails during sleep and returns 0, the fan stays off. Versions 2 and 3 run the fan, version 5 does not look at the sensor, version 6 leaves the fan off.
- `0xA6B4` stays as in the vendor version, because the three PWM functions and `0xA51B` in the code not traversed all call it **[V]**.
- The GPIO table at `0x2B27` sets pins A2 and A5 to their alternate function and A1 to output **[V]**. So `0x1804` and `0x1807` apparently both reach real pins, and `0x1803` does not **[I]**.
- **Windows does call `UPHK` [V, photo of the real machine].** After one test at level `D` of the old loader: screen off 1, standby 2, low power 6, wake 2, flag back to 0. At wake: `0x6B` = 34, `0x70` = 0, RPM = 0.
- **PWM `0x1804` = 0 stops the fan completely [V, user confirmed on the real machine, 2026-12-24].** Item `F` read back `0xD1C8 = A5h` and `0x1804 = 0` through I2EC, so the host mapping of these two bytes is correct.
- **Risk of losing the machine:** no way to recover the EC from outside is known (section 8). On 2026-12-24 the user read this warning and asked for an EC flashing item on the USB.
- Version 1: the machine works normally when awake after flashing (user report, 2026-12-24).
- After flashing: dump again; it may differ from the flashed file only at `0x4D` and `0x1B000–0x1FFFF`.

---

## 6. Reproducing the analysis

### 6.1 Checking the originals and splitting the banks

Run these from the project folder in one shell. Stop if any step fails. The two Python scripts use only the standard library. `verify_stock.py` checks the SHA-256 of the 17 listed paths, 18 APCBs (length, checksum, copies, token), the signs of each RAM version, UMA and Azalia in StdDefaults, and the slot A/B pair and PEI pair of each ROM. Files not on the list are not checked. Do not use this tool to confirm a modified image, a private dump or the state of a machine.

```sh
python3 tools/verify_stock.py
EC=ec/ITE_Eii_00_AS01_A_V02001B.T6.bin
python3 tools/ec8051.py "$EC" check
python3 tools/ec8051.py "$EC" func A5D4
python3 tools/ec8051.py "$EC" xref 91D1
python3 tools/ec8051.py "$EC" calls A5D4
WORK=$(mktemp -d /tmp/as01.XXXXXXXX)
python3 tools/ec8051.py "$EC" split "$WORK/ec"
cp ec/ifu.efi "$WORK/ifu.efi"
for ram in 16G 32G 64G; do
  cp bios/"$ram"/E.AS01* "$WORK/$ram.rom"
done
```

- After changing a tool, run `python3 -B tools/test_firmware.py` and `python3 -B -O tools/test_firmware.py`, one after the other: on macOS, two `acpiexec` running at once share a semaphore and corrupt the results. The tests run on data in RAM and temporary files, and cover wrong hashes, wrong RAM version, wrong checksums, mismatched copies, mismatched slots, wrong bank, the interrupt table and refusing to overwrite.
- `check` on the original EC gives 1241 entry points, 34026 bytes of code traversed and 56170 bytes that are not FFh. The remaining 22.5 KB or so is data or code not reached. This is a limited layout check. It does not check that a patch is correct, the EC checksum, or that flashing is safe.
- `func` follows direct branches and may include functions that are jumped to. `calls` also counts LJMP/AJMP. `calls A5D4` returns `0:A28A` at `A2B4`. The same instruction may appear under several entry points. Compare by bank and PC. Bank 1 uses `1:ADDR`.
- `xref` finds `MOV DPTR,#addr` in the traversed code, then prints extra `unreached bytes` lines for matching byte sequences elsewhere. Look at these lines before concluding "no reference". `calls` lists only direct calls and jumps. A function called through the interrupt table or a pointer table (0x2A48, 0x2CCB, 0x3664) does not show that caller; for example, `calls 0117` prints nothing. An empty result does not prove dead code. Indirect jumps and addresses computed through DPL/DPH or `INC DPTR` can still be missed. An instruction that loads DPTR does not prove an XDATA read or write.
- `split` creates two 64 KiB analysis images, replaces the reset vector, thunks and switch table, and adds fake code from `0x5000`. Do not use these artificial bytes, startup flow or callers for a patch. The tool refuses to overwrite existing files or to use an area that already has data for the fake code.

### 6.2 REA and Ghidra

[REA](https://github.com/morluto/rea) 7.2.0, Node 24.24.0, Ghidra 12.2, JDK 25. The CLI refuses Node 22.18.0. If the machine has an older Node, download version 24 from [nodejs.org/dist](https://nodejs.org/dist/), check it against `SHASUMS256.txt`, then put its `bin` folder at the front of PATH in the current shell. Run in the temporary folder created above. These commands only analyze files.

```sh
(
  set -e
  cd "$WORK"
  export JAVA_HOME=/opt/homebrew/opt/openjdk@25/libexec/openjdk.jdk/Contents/Home
  export GHIDRA_INSTALL_DIR=/opt/homebrew/opt/ghidra/libexec
  export REA_GHIDRA_STARTUP_TIMEOUT_MS=600000
  npx -y rea-agents@7.2.0 doctor --provider ghidra
  for b in 0 1; do
    npx -y rea-agents@7.2.0 decompile-all "$WORK/ec/bank$b.bin" --target-format raw-binary \
      --architecture 8051 --entry-point 0x0 --provider ghidra --output "$WORK/dec$b" --json > "ec$b.json"
  done
  npx -y rea-agents@7.2.0 decompile-all "$WORK/ifu.efi" --provider ghidra --output "$WORK/ifu" --json > ifu.json
  for ram in 16G 32G 64G; do
    npx -y rea-agents@7.2.0 inspect-uefi-firmware "$WORK/$ram.rom" --max-depth 5 --json --full-output > "$ram-map.json"
    npx -y rea-agents@7.2.0 inspect-uefi-nvram "$WORK/$ram.rom" --json --full-output > "$ram-nv.json"
  done
)
```

Compare the SHA-256 in `subject.identity` of the REA results with the input file. The Evidence ID prefixes below record this review. A new run may create different IDs.

| Source | Evidence ID (prefix) | What was checked, and limits |
|---|---|---|
| EC split 0 / 1 | `ev_0bb6dedf0c1c` / `ev_9f0fe28783b7` | Run again after adding the interrupt table. 1538 / 786 function files, including common code and fake code. 0xDF8C, 0x8C35, 0x8C50, 0x2951, 0xE1DC and 0xEB38 were compared with the original 8051 code |
| ifu.efi | `ev_3ba9fdc5b3d0` | Reuses the decompile with the matching SHA-256; 0x4CE0, 0x43D0 and 0x422C were read. The utility was not run |
| NVRAM 16G | `ev_6eece4d9e8ed` | StdDefaults, offset and length of AmdSetupPHX. GUID compared with the IFR |
| UEFI 64G | `ev_afadfce74dc6` | REA reports that the first 16 MiB are not parsed at the flash layer. UEFIExtract and the original bytes were also used to check the APCBs |

### 6.3 BIOS

`iasl` is in Homebrew's `acpica`. The other two tools are downloaded from GitHub and are not in PATH; check the SHA-256 of the executable, then add it to PATH:

| Tool | Source | SHA-256 of the executable |
|---|---|---|
| UEFIExtract 0.40.0 | [LongSoft/UEFITool](https://github.com/LongSoft/UEFITool/releases/tag/0.40.0), `universal_mac` | `7efee6f2f5656c41aaa84ace6b2d93050849236d9b25af51da89ba5aa133f283` |
| IFRExtractor-RS 1.6.1 | [LongSoft/IFRExtractor-RS](https://github.com/LongSoft/IFRExtractor-RS/releases/tag/v1.6.1), `macos` | `4eb297a09c460ca6c6fb57e5435101994488d285e2a4c15cd2906e47df627ee8` |

**Use only real copies.** UEFIExtract writes its results next to the input. Do not point a symlink at the vendor folders.

```sh
(
  set -e
  cd "$WORK"
  for ram in 16G 32G 64G; do
    UEFIExtract "$ram.rom" all > "$ram.log" 2>&1
    mkdir "$ram"
    for mod in Setup CbsSetupDxePHX AmdPbsSetupDxe AodDxe; do
      src=$(find "$ram.rom.dump" -path "*5C60F367*/* $mod/1 PE32 image section/body.bin")
      cp "$src" "$ram/$mod.efi"
      (cd "$ram" && ifrextractor "$mod.efi" all)
    done
    cp "$(find "$ram.rom.dump" -path "*C118F50D*/0 Raw section/body.bin")" "$ram/DSDT.aml"
    (cd "$ram" && iasl -d DSDT.aml)
  done
)
```

---

## 7. Guide by type of mod

These have run on a real machine: the ACPI loader (section 4.9), the EC images that stop the fan during sleep (section 5.10), and one fan stop with item `F` of the old loader (section 5.10). The rest has not been tested. Do not infer a safety level from the order of the table. Runtime actions can still affect heat or charging, or cause a lasting write on the next boot.

| Goal | Location | Method and risk |
|---|---|---|
| Charge limit / bypass | XDATA 0x91D1 | Compare the driver, the model and the EC version. See both conditions in section 5.6 |
| Custom fan | XDATA 0x91C8, 0x1804 | The host write path is confirmed on the real machine (section 5.10), but rule 9 forbids writing these two bytes and there is no automatic return path. Keep it automatic, see section 5.5 |
| LED | XDATA 0x9187 and the two write groups in section 5.7 | No flashing needed. Write only the ranges in rule 9 |
| VRAM size | EC RAM 0x9F/0xA0 | The BIOS may write the APCB and reset. The IFR list does not guarantee that a value works with each RAM version. An EC reset clears the value to 0. See section 4.6 |
| Power limits, CBS settings | variable `AmdSetupPHX` | Write the UEFI variable. Back up the variable first. A wrong value may leave the machine unable to boot |
| Default fan curve, charge current | EC 0xA5D4, 0xABCB | Patch the EC image. If it breaks, an external way to program the EC is needed |
| Logo | FFS 0x1000108, section 4.3 | Keep the FV, FFS, section and BMP structure. Decompress again to check |
| Opening hidden menus | Setup's IFR, AMITSE data | Inside the compressed DXE FV and the signed range: breaks the capsule signature |
| Fixing ACPI/DSDT | file `C118F50D` | Use the loader in section 4.9, no flashing needed. Changing it in the ROM is like the row above |
| RAM configuration (APCB) | section 4.2 | Change every copy, recalculate the checksums. Highest risk of not booting |

### EC patch procedure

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

### BIOS patch procedure

1. Choose the ROM that matches the RAM and check its hash. It is best to patch a dump of that same machine, to keep its Windows key, fTPM NVRAM and NVRAM. When using a dump, first read the real-machine dump part of section 4.2.
2. Find the signed ranges and the number of copies (sections 4.2, 4.3).
3. Patch, recalculate the checksums (APCB, FFS, FV) and compress again if needed.
4. Open the result with UEFIExtract and compare the log, signed ranges, checksums and each decompressed module **with the exact input image**. If there is a new parse error, an unexpected change, or a signature that was valid no longer is, stop before flashing. A real machine's dump already has an invalid capsule signature (section 4.3), so for a dump that line says nothing. A correct checksum does not restore a signature.
5. Check the PSB state on the real machine before flashing.

---

## 8. Recovery

- **Broken BIOS:** write the original dump back to the 32 MiB SPI chip with an external programmer. The slot A/B structure may recover from some PSP/AGESA faults by itself **[I]**, but it does not cover the main FV (section 4.2). Do not count on it.
- **Save the BitLocker recovery key before flashing the BIOS.** Writing an old dump also returns the fTPM NVRAM to an old state, so Windows may ask for this key **[I]**.
- **Do not write the whole vendor ROM if you have a dump of the machine.** Region `0x19B0000` of the vendor ROM is all FFh, so the Windows OEM key and fTPM data may be lost **[I]**.
- **AMI USB recovery: unclear.** The PEI module `FsRecovery` contains the file name `1AZKI.BIN` **[V]**, apparently the name of the recovery image on USB **[I]**. How to trigger it: **[U]**. It may not run when the machine hangs in DXE. Do not treat it as a way back.
- **Broken EC.** No complete 131072-byte EC image and no `ITE EC-V` string was found in the three ROMs or in the 3228 `body.bin` files of each ROM after `UEFIExtract all` **[V]**. The search does not rule out an image that is a different version, split up or not decompressed. Do not rely on flashing the BIOS to recover the EC. The EC apparently uses flash inside the chip (the header of `FEC64.NSH` says "eFlash") **[I]**, so an ordinary SPI programmer may not be able to recover it. External programming of the EC on this board: **[U]**. For the dumped machine, the vendor file can replace the EC dump because only the self-written byte `0x4D` differs (section 5.9). Neither the EC dump nor the vendor file can recover a dead EC without such a method, because `ifu` needs the EC to answer. A possible route is an Arduino Mega with [ecflash](https://github.com/system76/ecflash) **[I]**; the chip ID and the pinout are still missing. Its `isp` command saves `backup.rom`, then **erases and writes** if that differs from the file it was given; the code must be changed to stop after the save step if you only want to read. **The modified EC images so far (section 5.10) were flashed without such a method. Every further flash still risks losing the machine: remind the user first, and find this method as soon as possible.**

---

## 9. Open items

- Brightness: whether version 3 looks right in Windows and on Linux (no version was reported on Linux yet), whether level 6 flickers, and how much light the panel gives at each level (section 4.9).
- Linux: whether removing `acpi=strict` with group `heartbeat` stops the unexpected restarts (section 4.9).
- 0x133: boot about 10 times through a loader with `touch_pin_off` and Goodix enabled; who writes `18043B00` to pin 32 (section 4.9).
- The new loader on the real machine: Secure Boot, item `D` with the F7 menu, which install script put a loader on the internal drive and whether it ran correctly; what wakes the CPU during sleep (section 4.9).
- PSB fuse state, model and voltage of the SPI chip, exact ID of the EC chip (needs the real machine). The `/S` branch of `ifu` prints a line `SPIDeviceID=` (function `0x2C74`) **[V]**; take a photo of the screen while dumping to get this ID. It is the ID of the flash, and may not lead to the EC chip ID **[I]**.
- Whether ROM Armor is on.
- Which BIOS menus really appear on the machine (needs photos of the tabs).
- Whether the fan, charging and keyboard work normally after an EC dump (`FC` branch) without powering off.
- What sets bits 1 and 2 of XDATA `0x9554` to trigger the EC crash dump (leads in section 5.8).
- When the machine rewrites the APCB and APOB; the meaning of the `GNBG` group and PSP soft fuse `0xC141`.
- Which software writes EC RAM 0x9F/0xA0. Whether a restart, a shutdown or sleep resets the EC.
- The host's I2EC mapping for the whole range `0x90xx–0x97xx`, and which software uses the mailbox `0x96F0`.
- The sensor value when an SMBus transaction fails, and the loads on PWM 0x1803 and 0x1807.
- Confirming the BQ24780S charger and the current sense resistor, bypass behavior at 0% battery, the meaning of APCB token `0xB331378E`.
- The handler tables for the buttons and the slide-out keyboard in the EC.
