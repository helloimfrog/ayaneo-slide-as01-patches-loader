#!/bin/sh
# Build the USB loader and the EC flash kits. Copy out/EFI and out/ecflash to a FAT32 (MBR) drive.
# Needs iasl, clang and an lld-link (LLVM, or the rust-lld of a Rust toolchain).
# tools/test_firmware.py checks that the C patcher and patch_acpi.py agree.
set -eu
cd "$(dirname "$0")"
LLD=${LLD:-$(command -v lld-link || ls "$HOME"/.rustup/toolchains/*/lib/rustlib/*/bin/rust-lld 2>/dev/null | head -1)}
[ -n "$LLD" ] || { echo "ERROR: lld-link not found" >&2; exit 1; }
mkdir -p out
python3 -B ../patch_acpi.py --header > out/patches.h
python3 -B build_ecflash.py
iasl -p out/signal uphk.asl > out/iasl.log || { cat out/iasl.log >&2; exit 1; }
iasl -D DIRECT -p out/direct uphk.asl > out/iasl.log || { cat out/iasl.log >&2; exit 1; }
for t in signal direct; do echo "static const u8 AML_$t[] = {"; xxd -i < out/$t.aml; echo "};"; done > out/uphk.h
FLAGS="-std=c11 -Wall -Wextra -Werror -O1 -Iout ${EXTRA:-}"
mkdir -p out/EFI/BOOT
clang --target=x86_64-unknown-windows $FLAGS -ffreestanding -fno-builtin -fno-stack-protector \
    -mno-red-zone -mno-stack-arg-probe -c acpifix.c -o out/acpifix.o
"$LLD" -flavor link /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib /Brepro \
    /out:out/EFI/BOOT/BOOTX64.EFI out/acpifix.o
shasum -a 256 out/EFI/BOOT/BOOTX64.EFI
