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

## Where things are

| Folder | Contents |
|---|---|
| `patches/` | every fix, one numbered folder each (table below) |
| `vendor/` | the untouched vendor packages (section 2) |
| `loader/` | "Frog's OS Loader For AS01": applies the patches at boot, flashes the EC. Build output in `loader/out/` |
| `tools/` | Python that runs on the build computer: checks, analysis, builders, tests |
| `scripts/` | what runs on the Slide, or on a PC with a programmer, to dump or measure |
| `docs/` | sections 3 to 9 of these notes |
| `dumps/` | private dumps. Never commit them |

**This file is the only one that loads by itself.** A section number always means the file in this table:

| Section | File | Read it before you |
|---|---|---|
| 1, 2 | this file | do anything |
| 3 | [3-flash-and-dump.md](docs/3-flash-and-dump.md) | flash, dump, or run a script on the machine |
| 4.1–4.8 | [4-bios.md](docs/4-bios.md) | touch a ROM, a BIOS dump, a UEFI variable or Secure Boot |
| 4.9 | [4.9-loader.md](docs/4.9-loader.md) | change or install the loader, sign, or measure sleep |
| 5 | [5-ec.md](docs/5-ec.md) | touch the EC image, EC RAM, XDATA or an I/O port |
| 6 | [6-reproduce.md](docs/6-reproduce.md) | repeat the analysis or change a tool |
| 7 | [7-mod-guide.md](docs/7-mod-guide.md) | write a new patch |
| 8 | [8-recovery.md](docs/8-recovery.md) | flash anything |
| 9 | [9-open-items.md](docs/9-open-items.md) | pick the next thing to test |

### Fixes

| Folder | Fault | Parts | On the real machine |
|---|---|---|---|
| [01-ac-status](patches/01-ac-status/README.md) | Windows loses the battery % while charging | ACPI | works |
| [02-touch-bluescreen](patches/02-touch-bluescreen/README.md) | blue screen 0x133 at startup | ACPI, loader | ran, needs more boots |
| [03-power-button](patches/03-power-button/README.md) | the power button does not wake the machine | ACPI, loader | works |
| [04-sleep-fan](patches/04-sleep-fan/README.md) | the fan keeps running in sleep | EC, new ACPI table, loader | works |
| [05-low-battery-fan](patches/05-low-battery-fan/README.md) | the fan fails after the battery was at 15 % or below | EC | in use, fault never reproduced |
| [06-linux-heartbeat](patches/06-linux-heartbeat/README.md) | Linux restarts by itself without `acpi=strict` | ACPI | active, no restart seen so far |
| [07-linux-wake-hang](patches/07-linux-wake-hang/README.md) | Linux wakes to a black screen | new ACPI table, loader | works |
| [08-brightness](patches/08-brightness/README.md) | lowest and highest brightness look the same | ACPI, loader | tried |
| [09-sleep-lights](patches/09-sleep-lights/README.md) | the stick lights stay on in sleep | new ACPI table (called by the one of 04), loader | not tried yet |

A folder is `<number>-<name>`. Numbers never change; a new fix takes the next one. It holds a `README.md` (fault, patch, state, evidence) and only the parts it needs:

| File | What it is | How it gets in |
|---|---|---|
| `acpi.py` | changed bytes of an ACPI table (`GROUPS`) | by itself: `tools/patch_acpi.py` reads every one, and the loader applies every group on each system unless the `loader.h` of the fix rules it out (03, 08) |
| `ec.py` | changed bytes of the EC image (`PATCHES`) | by itself: `tools/build_ec.py` puts every one into the image. This makes a new EC version: raise the number in `loader/build_ecflash.py` and `loader/acpifix.c`, and update the hash in the tests and in section 5.10 |
| `*.asl` | a new ACPI table | `loader/build.sh` compiles every one to `AML_<file name>` in `<file name>.h`; the `loader.h` of the fix must include that header and add the table |
| `loader.h` | C code that runs at boot. All loader code that belongs to one fix goes here, not into `acpifix.c` | `loader/acpifix.c` must include and call it |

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
10. **Read the section for a subject before you change, flash or write anything there**, and the `README.md` of the fix. Most warnings are only in those files.
11. **Also forbidden**, because the damage is lasting or the effect is not known:
    - Booting the vendor's EC USB kit (`vendor/ec/`) for any other purpose than flashing: it flashes the EC without asking (section 3).
    - Writing a modified ROM with AFU, or the images in `dumps/as01-dump-acpi/` in any way (sections 4.3, 4.9).
    - Overwriting `[0x19B0000, 0x19C0000)` of the BIOS chip: it holds the Windows key (section 4.3).
    - `Restore Factory Keys`, `Reset To Setup Mode`, and `Update` or `Delete` on `db` in the BIOS (sections 4.3, 4.9).
    - Sending `DC`, `FC`, `FD` or `FE` to port `66h`, or any byte to ports `68h`/`6Ch`: this can put the EC into flash mode or reset it (section 5.3). The dump and flash scripts do this, when the user asks for them.
    - Test-writing EC RAM `0x9F`/`0xA0`: the BIOS takes them as the VRAM size at the next boot (section 4.6).
    - `flashrom -p internal` (section 3), and loading a DSDT taken from the ROM into Windows (section 4.8).
    - Raising the charge voltage or current without the datasheets of the cell and the charger: fire hazard (section 5.6).
    - Patch code in EC flash `0x1B000–0x1FFFF`: the EC erases it by itself (section 5.8).

---

## 2. File inventory

Source: `vendor/bios/` comes from the vendor package `AS01-BIOS-20240606-CN` (folder `AYANEO/`), `vendor/ec/` from the package `SLIDE_EC_20240628` (folder `EC/`). The repo keeps only the files needed for analysis and flashing, with names and contents unchanged. The readmes, release notes and `bootia32.efi` (32-bit bootloader) were left out.

### BIOS: `vendor/bios/{16G,32G,64G}/`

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

### EC: `vendor/ec/`

| File | Size | SHA-256 |
|---|---|---|
| `ITE_Eii_00_AS01_A_V02001B.T6.bin` | 131072 B | `c710986f9f89c84d27d386f3b618adbe53659239e55519199f7c3f138f4282cb` |
| `ifu.efi` (ITE Flash Utility 2.3.1a) | 106336 B | `16c0827384c6b4509799d02d7560b413642e413582591b49fd6f428896b28176` |

- The `vendor/ec/` folder keeps the layout of the vendor's USB root: `FEC64.NSH`, `EFI/BOOT/Startup.nsh` and `EFI/BOOT/BootX64.efi`.
- Vendor readme: this EC version adds **bypass power supply** (direct power, not through the battery).
- EC version read from the code: `0.1B.1`, build `2024-06-27 11:58:43` **[V]**. The dumped machine runs exactly this version (section 5.9), so the EC analysis in section 5 applies to it as is **[V, dump]**.

All 17 vendor files in the repo are listed in [stock.sha256](tools/stock.sha256), including the EFI bootloader and the scripts. The hashes record the current set of files; they do not prove where it was downloaded from.

### Misleading metadata

- The comment at the top of `FEC64.NSH` says `EC_AB08_V8_3_0_0_59.bin`, 2023/12/02. It is an old comment from another project. The command below it still flashes the correct AS01 file.
- The string `INTEL ADL` in the EC is left over from a template; the date and time next to it are real.
- The BIOS contains a Microchip EC image at 0x81000, apparently left over from an AMD reference board **[I]**. The machine's real EC is ITE.
- The ASCII string `AYANEO` was not found in the three raw ROM files **[V]**. The DMI strings `AYANEO`, `SLIDE`, `AS01` are in the static SMBIOS table in the compressed DXE FV, file `DAF4BF89-CE71-4917-B522-C89D32FBC59F` **[V]**.
