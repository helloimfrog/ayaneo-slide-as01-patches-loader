# 3. The vendor's flashing procedure

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../AGENTS.md).

## BIOS (Windows, administrator, on AC power)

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

## EC (UEFI Shell)

**Autorun warning [V].** `EFI/BOOT/Startup.nsh` checks `fs0:` to `fs8:` in order. Each time it finds `FEC64.NSH` it sets the variable `test` again, so the last matching drive wins. The script calls `FEC64.NSH` without asking for confirmation. Do not boot this USB kit to reach a shell for checks or backups.

The vendor readme describes a FAT32 USB drive with the contents of `vendor/ec/` in its root, AC power connected, then F7 and boot from USB. The vendor mentions trying again if the screen goes black and the machine restarts by itself. Do not apply that blindly to an ACK error, a write error or a modified image.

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

## Dumping a real machine

Run these only when the user asks. `dump_bios_windows.bat` ran correctly on a 32G machine **[V, dump]**. `dump_ec.nsh` also read the EC correctly, twice with identical results **[V, dump]**. `dump_bios_linux.sh` has not run on real hardware. Keep dumps outside the repo, or in `dumps/as01-dump-*/` (gitignored by that name, so keep the prefix). Do not commit them.

| Script | Where it runs | What it does |
|---|---|---|
| [dump_bios_windows.bat](../scripts/dump_bios_windows.bat) | Slide, Windows, administrator | AFU `/O`, reads the BIOS twice. Needs `AFUWINx64.exe` and `amigendrv64.sys` in the same folder, or the repo layout |
| [dump_bios_linux.sh](../scripts/dump_bios_linux.sh) `spi [chip]` | another PC with a CH341A | reads the SPI chip twice; both reads must match |
| `dump_bios_linux.sh info` | Slide, Linux | DMI, ACPI, UEFI variables, 256 bytes of EC RAM. Does not dump the BIOS |
| `dump_bios_linux.sh compare A B` | any machine | compares two BIOS dumps. Still returns exit code 0 when there is an `OUTSIDE NVRAM` line |
| [dump_ec.nsh](../scripts/dump_ec.nsh) | Slide, UEFI Shell | `mm 66 DD` twice like the vendor script, then `ifu /S 128 /j /k`. Reads twice in one run: `ec1.bin`, waits for a key, then `ec2.bin` |
| [collect_windows.bat](../scripts/collect_windows.bat) | Slide, Windows, administrator | read-only: sleep information, interrupts during sleep (`interrupts.etl`), `powercfg /energy`, drivers, live ACPI tables, minidumps. Ran correctly on the real machine |
| [hibernate.bat](../scripts/hibernate.bat) | Slide, Windows, administrator | enables Hibernate, turns off Fast Startup, then hibernates once as a test. Undo: `powercfg /h off`. Has not run on the real machine |
| [install_windows.bat](../loader/install_windows.bat) | Slide, Windows, administrator, run from the `loader/out/usb` folder | signs the loader and installs it on the internal drive (section 4.9). Type `remove` to uninstall. Tested only with simulated Windows commands |
| [install_linux.sh](../loader/install_linux.sh) | Slide, Linux, `sudo`, run from the `loader/out/usb` folder | same as above, `remove` uninstalls. Ran correctly on Alpine in QEMU. One of the two install scripts has apparently run on the real machine, because a loader is on its internal drive **[I]**; there is no log of it |
| [linux_sleep.sh](../scripts/linux_sleep.sh) | Slide, Linux, `sudo bash`, included in `loader/out/usb` | finds where sleep hangs. Each call runs the next test; after a hang, start Linux and run it again. Steps: 1 drivers only, 2 adds firmware and EC, 3 real sleep with a clock wake, 4 real sleep with a power button wake. The first step that hangs is retried with the PCIe ports kept awake (`ports`), then without S0i3 (`shallow`). A `START` without a `BACK` means a hang. It also records 10 bytes of EC RAM from `0xB0` (read-only). `log` only collects logs. Steps 1 to 4 have run on the real machine; `ports` and `shallow` only against a simulated `/sys` |
| [build_ec.py](../tools/build_ec.py) | any machine | builds the EC image that stops the fan during sleep (section 5.10). Flashes nothing |
| [dump_ec_startup.nsh](../scripts/dump_ec_startup.nsh) | EC dump USB | calls `dump_ec.nsh` at boot. Copy it as `EFI/BOOT/Startup.nsh` |

- `/O` is described as "Save current ROM image to file" in AFU's strings **[V]**. On the real machine it read all 32 MiB, twice with identical results **[V, dump]**.
- Two AFU reads should differ only in `[0xC1000, 0x121000)` and `[0x19B0000, 0x1A00000)` **[I]**. Two programmer reads with the machine off must be identical.
- **Compare a dump with the vendor ROM of the same RAM version.** Besides those two regions, `compare` also reports `OUTSIDE NVRAM` for the APCB at `0x525000` and the APOB region `[0x537000, 0x577000)`. The machine writes both itself (section 4.2) **[V, dump]**. A difference anywhere else needs an explanation.
- Do not use `flashrom -p internal`: its Phoenix support is not verified, and it may probe the EC ports.
- **EC dump USB** (FAT32): put only `EFI/BOOT/BootX64.efi`, `ifu.efi` and `dump_ec.nsh` on it, plus `EFI/BOOT/Startup.nsh` copied from `scripts/dump_ec_startup.nsh` if it should run by itself. Do not copy the vendor's `Startup.nsh`, `FEC64.NSH` or any `.bin` file. The autorun version starts reading after the shell's countdown; press ESC to skip it. Without `Startup.nsh`, type `fs0:` (or the correct USB drive), then `dump_ec`. `BootX64.efi` and `ifu.efi` are not digitally signed **[V]**, so with Secure Boot on this USB will most likely be blocked **[I]**. Save the BitLocker recovery key before changing Secure Boot. Use an **MBR partition table with a single FAT32 partition**: a USB of this kind has booted and dumped. A GPT USB formatted by macOS (with an empty EFI partition first) did not appear in the boot menu; the cause is **[U]**, possibly GPT or Secure Boot. On macOS: `diskutil eraseDisk FAT32 ECDUMP MBR diskN`, which erases the whole drive.
- Dump the BIOS before the EC. While it is being read, the EC turns interrupts off and stops its main loop (`0x0661`, `0x801B`) **[V]**, so fan and charging control are not updated. The wait loops in `ifu` have no timeout **[V]**. If it hangs, hold the power button; the flash contents are most likely intact **[I]**. If you see "EC ACK Fail", discard the result and do not retry.
- An EC dump passes when it is exactly 131072 bytes, both reads have the same SHA-256, and, for EC `00 1B 01`, the command below prints nothing. The command skips `0x4D` and `0x1B000–0x1FFFF` (section 5.8). Many printed lines mean a different version or a read of the wrong region. Section 5.9 has the real machine's result.

```sh
cmp -l vendor/ec/ITE_Eii_00_AS01_A_V02001B.T6.bin ec1.bin |
  awk '{o=$1-1; if (o!=77 && o<110592) printf "DIFF %05X\n", o}'
```
