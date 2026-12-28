# 6. Reproducing the analysis

The rules, the labels [V] [I] [U] and the list of sections are in [AGENTS.md](../AGENTS.md).

## 6.1 Checking the originals and splitting the banks

Run these from the project folder in one shell. Stop if any step fails. The two Python scripts use only the standard library. `verify_stock.py` checks the SHA-256 of the 17 listed paths, 18 APCBs (length, checksum, copies, token), the signs of each RAM version, UMA and Azalia in StdDefaults, and the slot A/B pair and PEI pair of each ROM. Files not on the list are not checked. Do not use this tool to confirm a modified image, a private dump or the state of a machine.

```sh
python3 tools/verify_stock.py
EC=vendor/ec/ITE_Eii_00_AS01_A_V02001B.T6.bin
python3 tools/ec8051.py "$EC" check
python3 tools/ec8051.py "$EC" func A5D4
python3 tools/ec8051.py "$EC" xref 91D1
python3 tools/ec8051.py "$EC" calls A5D4
WORK=$(mktemp -d /tmp/as01.XXXXXXXX)
python3 tools/ec8051.py "$EC" split "$WORK/ec"
cp vendor/ec/ifu.efi "$WORK/ifu.efi"
for ram in 16G 32G 64G; do
  cp vendor/bios/"$ram"/E.AS01* "$WORK/$ram.rom"
done
```

- After changing a tool, run `python3 -B tools/test_firmware.py` and `python3 -B -O tools/test_firmware.py`, one after the other: on macOS, two `acpiexec` running at once share a semaphore and corrupt the results. The tests run on data in RAM and temporary files, and cover wrong hashes, wrong RAM version, wrong checksums, mismatched copies, mismatched slots, wrong bank, the interrupt table and refusing to overwrite.
- `check` on the original EC gives 1241 entry points, 34026 bytes of code traversed and 56170 bytes that are not FFh. The remaining 22.5 KB or so is data or code not reached. This is a limited layout check. It does not check that a patch is correct, the EC checksum, or that flashing is safe.
- `func` follows direct branches and may include functions that are jumped to. `calls` also counts LJMP/AJMP. `calls A5D4` returns `0:A28A` at `A2B4`. The same instruction may appear under several entry points. Compare by bank and PC. Bank 1 uses `1:ADDR`.
- `xref` finds `MOV DPTR,#addr` in the traversed code, then prints extra `unreached bytes` lines for matching byte sequences elsewhere. Look at these lines before concluding "no reference". `calls` lists only direct calls and jumps. A function called through the interrupt table or a pointer table (0x2A48, 0x2CCB, 0x3664) does not show that caller; for example, `calls 0117` prints nothing. An empty result does not prove dead code. Indirect jumps and addresses computed through DPL/DPH or `INC DPTR` can still be missed. An instruction that loads DPTR does not prove an XDATA read or write.
- `split` creates two 64 KiB analysis images, replaces the reset vector, thunks and switch table, and adds fake code from `0x5000`. Do not use these artificial bytes, startup flow or callers for a patch. The tool refuses to overwrite existing files or to use an area that already has data for the fake code.

## 6.2 REA and Ghidra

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

## 6.3 BIOS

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
