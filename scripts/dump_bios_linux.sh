#!/usr/bin/env bash
# Read-only backup helper for AYANEO Slide (AS01). Contains no flash write path.
set -euo pipefail
umask 077

usage() {
  cat <<'EOF'
Usage:
  dump_bios_linux.sh spi [chip]    On ANOTHER PC with a CH341A clipped to the Slide's SPI chip.
                                    Reads the 32 MiB BIOS chip twice. [chip] = flashrom -c name.
  dump_bios_linux.sh info          On the Slide itself. Saves DMI, ACPI tables, UEFI variables
                                    and a 256-byte EC RAM snapshot. Does NOT dump the BIOS.
  dump_bios_linux.sh compare A B   Check and compare two BIOS dumps (AFU, SPI or vendor ROM).

No mode dumps the EC flash. See dump_ec.nsh for that.
Output goes to a new private folder: ~/as01-dump-<mode>-<time>
EOF
  exit 2
}

die() { echo "STOP: $*" >&2; exit 1; }

# check_pair strict|nvram A B. strict: any difference fails.
check_pair() {
  python3 -I - "$@" <<'EOF'
import hashlib
import sys

SIZE, BLOCK = 0x2000000, 0x1000
NVRAM = ((0xC1000, 0x121000), (0x19B0000, 0x1A00000))
mode, paths = sys.argv[1], sys.argv[2:]
failed = False


def fail(message):
    global failed
    failed = True
    print("FAIL:", message)


images = []
for path in paths:
    with open(path, "rb") as handle:
        data = handle.read()
    images.append(data)
    print(f"{hashlib.sha256(data).hexdigest()}  {path}")
    if len(data) != SIZE:
        fail(f"{path}: {len(data)} bytes, expected {SIZE}")
        continue
    if max(data.count(0xFF), data.count(0)) > SIZE * 0.98:
        fail(f"{path}: almost entirely FF or 00")
    if data[:SIZE // 2] == data[SIZE // 2:]:
        fail(f"{path}: both 16 MiB halves are identical (address wrap)")
    if data[0x20000:0x20004] != bytes.fromhex("aa55aa55"):
        fail(f"{path}: no AMD EFS signature at 0x20000")
    if any(data[i:i + 4] != b"_FVH" for i in (0x1000028, 0x1A00028, 0x1D00028)):
        print(f"WARN: {path}: firmware volumes are not at the stock offsets")

a, b = images
if len(a) == len(b) == SIZE:
    if a == b:
        print("Contents: IDENTICAL")
    else:
        print("Contents: DIFFERENT")
        offsets = [i for i in range(0, SIZE, BLOCK) if a[i:i + BLOCK] != b[i:i + BLOCK]]
        ranges = []
        for i in offsets:
            if ranges and ranges[-1][1] == i:
                ranges[-1][1] = i + BLOCK
            else:
                ranges.append([i, i + BLOCK])
        for low, high in ranges:
            inside = any(x <= low and high <= y for x, y in NVRAM)
            print(f"  [{low:#x}, {high:#x}) {'NVRAM area' if inside else 'OUTSIDE NVRAM: explain this'}")
        if mode == "strict":
            fail("two powered-off reads must be identical")
sys.exit(failed)
EOF
}

new_out() {
  OUT="$HOME/as01-dump-$1-$(date +%Y%m%d-%H%M%S)"
  mkdir "$OUT" || die "cannot create $OUT"
  echo "Output: $OUT"
}

fail_out() {
  mv "$OUT" "$OUT-FAILED"
  die "$*. NOT a recovery image. Files kept in $OUT-FAILED"
}

read_spi() {
  echo "+ flashrom -p ch341a_spi ${CHIP[*]+${CHIP[*]}} -r $1"
  ${ROOT[@]+"${ROOT[@]}"} flashrom -p ch341a_spi ${CHIP[@]+"${CHIP[@]}"} -r "$1" ||
    fail_out "flashrom failed (if it lists several chips, rerun: $0 spi '<chip name>')"
}

mode_spi() {
  command -v flashrom >/dev/null || die "flashrom is not installed"
  local marking volts answer
  CHIP=()
  if [ $# -eq 1 ]; then CHIP=(-c "$1"); fi

  cat <<'EOF'
WARNING: a wrong voltage can destroy the SPI chip. The Slide's chip model and
voltage are not documented. Some CH341A boards put 5 V on the data lines.
Read the marking, check its datasheet, and measure VCC and data lines first.
The Slide must be off, with charger unplugged and battery disconnected.
EOF
  read -r -p "Marking printed on the SPI chip: " marking
  [ -n "$marking" ] || die "read the chip marking first"
  read -r -p "Chip voltage from its datasheet (1.8 or 3.3): " volts
  case "$volts" in 1.8|3.3) ;; *) die "voltage must be 1.8 or 3.3" ;; esac
  read -r -p "Programmer measured at $volts V, battery and charger disconnected? Type YES: " answer
  [ "$answer" = YES ] || die "not confirmed"

  new_out spi
  ROOT=()
  if [ "$(id -u)" -ne 0 ]; then ROOT=(sudo); fi
  printf 'date: %s\nchip marking: %s\nvoltage: %s\nflashrom chip: %s\n' \
    "$(date)" "$marking" "$volts" "${1:-auto}" > "$OUT/info.txt"

  read_spi "$OUT/spi1.bin"
  read -r -p "Remove the clip, attach it again, then press Enter: " answer
  read_spi "$OUT/spi2.bin"
  if [ ${#ROOT[@]} -ne 0 ]; then sudo chown "$(id -u):$(id -g)" "$OUT/spi1.bin" "$OUT/spi2.bin"; fi

  if check_pair strict "$OUT/spi1.bin" "$OUT/spi2.bin" > "$OUT/report.txt"; then
    cat "$OUT/report.txt"
    echo "OK: two matching reads. Store copies in two places, outside the git repo."
  else
    cat "$OUT/report.txt"
    fail_out "checks failed"
  fi
}

mode_info() {
  local dmi=/sys/class/dmi/id io=/sys/kernel/debug/ec/ec0/io version
  [ "$(cat $dmi/board_vendor 2>/dev/null)" = AYANEO ] &&
    [ "$(cat $dmi/board_name 2>/dev/null)" = AS01 ] || die "this is not an AYANEO AS01"
  new_out info

  { uname -a; grep MemTotal /proc/meminfo
    grep -H . $dmi/{board_vendor,board_name,product_name,bios_vendor,bios_version,bios_date} || true
  } > "$OUT/info.txt" 2>/dev/null
  # Some entries are unreadable on some kernels, so each copy may be partial.
  copy() {
    sudo cp -r "$1" "$OUT/$2" 2>> "$OUT/skipped.txt" || echo "WARN: $1 missing or only partly copied"
  }
  copy /sys/firmware/dmi/tables dmi
  copy /sys/firmware/acpi/tables acpi
  copy /sys/firmware/efi/efivars efivars

  # ec_sys is loaded with its read-only default. This script never writes to it.
  if sudo modprobe ec_sys 2>> "$OUT/skipped.txt" &&
     sudo dd if=$io of="$OUT/ecram.bin" bs=1 count=256 2>> "$OUT/skipped.txt"; then
    version=$(sudo od -An -tx1 -N3 "$OUT/ecram.bin" | tr -d ' \n')
    echo "EC version bytes: $version"
    if [ "$version" = 001b01 ]; then
      echo "Same EC version as the vendor file in vendor/ec/. This does not prove identical flash."
    else
      echo "WARN: differs from the vendor file in vendor/ec/ (001b01)"
    fi
  else
    rm -f "$OUT/ecram.bin"
    echo "SKIPPED: EC RAM (ec_sys missing, or debugfs blocked by Secure Boot lockdown)"
  fi
  sudo chown -R "$(id -u):$(id -g)" "$OUT"
  echo "Done. This is NOT a BIOS or EC flash dump."
}

case "${1:-}" in
  spi)     [ $# -le 2 ] || usage; shift; mode=mode_spi ;;
  info)    [ $# -eq 1 ] || usage; shift; mode=mode_info ;;
  compare) [ $# -eq 3 ] || usage; shift; mode="check_pair nvram" ;;
  *)       usage ;;
esac
[ "$mode" = mode_info ] || command -v python3 >/dev/null || die "python3 is not installed"
$mode "$@"
