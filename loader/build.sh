#!/bin/sh
# Build the loader and the USB kit. Copy everything in out/usb to a FAT32 (MBR) drive.
# Needs iasl, clang and an lld-link (LLVM, or the rust-lld of a Rust toolchain).
# Memtest86+ (GPL-2.0) is downloaded once and checked. tools/test_firmware.py tests the parts.
set -eu
cd "$(dirname "$0")"
LLD=${LLD:-$(command -v lld-link || ls "$HOME"/.rustup/toolchains/*/lib/rustlib/*/bin/rust-lld 2>/dev/null | head -1)}
[ -n "$LLD" ] || { echo "ERROR: lld-link not found" >&2; exit 1; }
USB=out/usb
rm -rf "$USB"
mkdir -p "$USB/EFI/BOOT" "$USB/EFI/AS01"
python3 -B ../tools/patch_acpi.py --header > out/patches.h
python3 -B build_ecflash.py
for asl in ../patches/*/*.asl; do
    t=$(basename "$asl" .asl)
    iasl -p "out/$t" "$asl" > out/iasl.log || { cat out/iasl.log >&2; exit 1; }
    { echo "static const u8 AML_$t[] = {"; xxd -i < "out/$t.aml"; echo "};"; } > "out/$t.h"
done
{ echo "static const u8 FONT[] = {"; xxd -i < font.bin; echo "};"; } > out/font.h
FLAGS="-std=c11 -Wall -Wextra -Werror -O1 -Iout ${EXTRA:-}"
clang --target=x86_64-unknown-windows $FLAGS -ffreestanding -fno-builtin -fno-stack-protector \
    -mno-red-zone -mno-stack-arg-probe -c acpifix.c -o out/acpifix.o
"$LLD" -flavor link /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib /Brepro \
    /out:"$USB/EFI/BOOT/BOOTX64.EFI" out/acpifix.o

MEMTEST=out/mt86plus_9.20.binaries.zip
[ -f "$MEMTEST" ] || { curl -fsSL -o "$MEMTEST.part" https://www.memtest.org/download/v9.20/mt86plus_9.20.binaries.zip && mv "$MEMTEST.part" "$MEMTEST"; }
echo "343618e528bc8960c29a99eed86a35b78f39f39cf15ca21395e4876b26e5b3e3  $MEMTEST" | shasum -a 256 -c - >/dev/null
unzip -p "$MEMTEST" mt86p_920_x86_64_unsigned > "$USB/EFI/AS01/memtest.efi"

# With a key on this computer: sign the two programs, and add the certificate for the BIOS (docs/4.9-loader.md).
# Never sign the EC flash tools: a trusted shell starts any file. A test build (EXTRA) stays unsigned too.
KEY=${KEY:-$HOME/.config/frogs-os-loader}
if [ -f "$KEY/db.key" ] && [ -z "${EXTRA:-}" ]; then
    for f in EFI/BOOT/BOOTX64.EFI EFI/AS01/memtest.efi; do
        osslsigncode sign -h sha256 -certs "$KEY/db.pem" -key "$KEY/db.key" -in "$USB/$f" -out out/signed.efi >/dev/null
        mv out/signed.efi "$USB/$f"
    done
    openssl x509 -in "$KEY/db.pem" -outform der -out "$USB/EFI/AS01/AS01.cer"
    echo "Signed with $KEY"
fi

cp install_linux.sh install_windows.bat ../scripts/linux_sleep.sh "$USB/"
(cd "$USB" && find EFI -type f | LC_ALL=C sort | xargs shasum -a 256 > SHA256SUMS)
shasum -a 256 "$USB/EFI/BOOT/BOOTX64.EFI"
