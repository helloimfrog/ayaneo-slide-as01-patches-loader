#!/bin/sh
# Install Frog's Bootloader on the EFI partition of an AYANEO Slide (AS01).
#   sudo sh install_linux.sh          install or update
#   sudo sh install_linux.sh remove   take it away again
# Keeps every other boot entry. Signs the loader and memtest with the sbctl key of this machine, or,
# where only sbsign exists, with a key made here. The EC flash tools stay unsigned on purpose.
# ESP=/path before the command chooses another EFI partition mount point.
set -eu
LC_ALL=C; export LC_ALL
VARS=/sys/firmware/efi/efivars
KEYS=/var/lib/frogs-bootloader
LOADER='\EFI\AS01\loader.efi'
fail() { echo "STOP: $*" >&2; exit 1; }
need() { for c; do command -v "$c" >/dev/null || fail "please install $c"; done; }
hexdump_of() { od -An -v -tx1 | tr -d ' \n'; }

[ "$(id -u)" = 0 ] || fail "run this with sudo"
[ "$(cat /sys/class/dmi/id/board_vendor) $(cat /sys/class/dmi/id/board_name)" = "AYANEO AS01" ] || fail "this machine is not an AYANEO AS01"
[ -d $VARS ] || fail "Linux was not started in UEFI mode"
need efibootmgr findmnt od base64 sha256sum

if [ -z "${ESP:-}" ]; then
    for m in /efi /boot/efi /boot; do
        [ -d "$m/EFI" ] && [ "$(findmnt -no FSTYPE -T "$m" | tail -1)" = vfat ] && ESP=$m && break
    done
fi
[ -d "${ESP:-/none}/EFI" ] || fail "no mounted EFI partition at /efi, /boot/efi or /boot. Mount it, or set ESP=/path"
device=$(basename "$(findmnt -no SOURCE -T "$ESP" | tail -1)")
part=$(cat "/sys/class/block/$device/partition") || fail "$ESP is not on a partition"
disk=/dev/$(basename "$(dirname "$(readlink -f "/sys/class/block/$device")")")
here=$ESP/EFI/AS01
echo "EFI partition: $ESP ($disk, partition $part)"

# Our own entry, and entries of other systems that "Fix Invalid Signature" made start through the loader.
entries() { efibootmgr | grep -iF "$LOADER" | sed -n "s/^Boot\\([0-9A-Fa-f]\\{4\\}\\)[* ]*Frog's Bootloader.*/\\1/p"; }
others() { efibootmgr | grep -iF "$LOADER" | grep -v "^Boot[0-9A-Fa-f]\{4\}[* ]*Frog's Bootloader" || true; }
drop_entries() { for n in $(entries); do efibootmgr -q -b "$n" -B; done; }

if [ "${1:-}" = remove ]; then
    [ -z "$(others)" ] || fail "some boot entries still start through the loader. In the loader: Tools, D, then X. Then run this again"
    drop_entries
    rm -rf "$here"
    echo "Removed. The other boot entries were not touched."
    exit 0
fi
[ -z "${1:-}" ] || fail "unknown option $1"

cd "$(dirname "$0")"
sha256sum -c SHA256SUMS >/dev/null 2>&1 || fail "the kit is damaged, copy it again"

# Sign copies in a private folder.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp EFI/BOOT/BOOTX64.EFI "$work/loader.efi"
cp EFI/AS01/memtest.efi "$work/memtest.efi"
find_cert() { for cert in /var/lib/sbctl/keys/db/db.pem /usr/share/secureboot/keys/db/db.pem; do [ -f "$cert" ] && return; done; cert=; }
cert=
if command -v sbctl >/dev/null; then
    find_cert
    [ -n "$cert" ] || { sbctl create-keys; find_cert; }
    [ -n "$cert" ] || fail "sbctl made no key"
    for f in loader memtest; do sbctl sign "$work/$f.efi" >/dev/null || fail "sbctl could not sign $f"; done
elif command -v sbsign >/dev/null; then
    need openssl
    cert=$KEYS/db.pem
    [ -f "$cert" ] || (umask 077; mkdir -p $KEYS; openssl req -new -x509 -newkey rsa:2048 -sha256 -days 7300 -nodes \
        -subj "/CN=Frog's Bootloader key/" -keyout $KEYS/db.key -out $cert 2>/dev/null) || fail "no key"
    for f in loader memtest; do sbsign --key $KEYS/db.key --cert $cert --output "$work/$f.efi" "$work/$f.efi" 2>/dev/null || fail "sbsign could not sign $f"; done
fi

secure=$(od -An -tu1 $VARS/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c 2>/dev/null | awk '{print $5}')
enrolled=no
if [ -n "$cert" ]; then
    sed '/^-----/d' "$cert" | base64 -d > "$work/AS01.cer"
    [ -s "$work/AS01.cer" ] || fail "cannot read $cert"
    der=$(hexdump_of < "$work/AS01.cer")
    db=$(cat $VARS/db-d719b2cb-3d3a-4596-a3bc-dad00e67656f 2>/dev/null | hexdump_of)
    case $db in *"$der"*) enrolled=yes ;; esac
fi

bios_steps() {
    cat <<'T'

To let Secure Boot accept the loader, once:
  1. BIOS (Esc or Del at power-on) > Security > Secure Boot > Secure Boot Mode: Custom > Key Management
  2. Authorized Signatures (db) > Append > load from a file > EFI > AS01 > AS01.cer > Public Key Certificate
  3. Save and exit.
Never choose "Restore Factory Keys" or "Reset To Setup Mode": they delete the keys you already have.
T
}

mkdir -p "$here"
[ "$(df -Pk "$here" | awk 'NR==2 {print $4}')" -gt 8192 ] || fail "the EFI partition has less than 8 MB free"
[ "$enrolled" = no ] || echo "Secure Boot: the firmware already trusts the signing key"
[ -z "$cert" ] || cp "$work/AS01.cer" "$here/AS01.cer"
if [ "${secure:-0}" = 1 ] && [ $enrolled = no ]; then
    [ -n "$cert" ] || fail "Secure Boot is on and nothing here can sign. Install sbctl or sbsigntools, or use install_windows.bat"
    sync
    echo "NOT INSTALLED YET: Secure Boot is on, and the firmware does not know the signing key."
    bios_steps
    echo "Then run this script again."
    exit 2
fi

put() { cp "$1" "$2.new"; mv -f "$2.new" "$2"; }
put "$work/loader.efi" "$here/loader.efi"
put "$work/memtest.efi" "$here/memtest.efi"
rm -rf "$here/ecflash"
cp -R EFI/AS01/ecflash "$here/"

# The menu shows folder names. Give the folder that started this system its real name.
current=$(efibootmgr | sed -n 's/^BootCurrent: //p')
folder=$(efibootmgr | grep -i "^Boot${current:-none}" | tr '[:upper:]' '[:lower:]' | sed -n 's/.*\\efi\\\([^\\]*\)\\.*/\1/p')
name=$(. /etc/os-release; echo "$NAME")
touch "$here/names.txt"
case $folder in
    ''|as01|microsoft) ;;
    *) grep -qi "^$folder=" "$here/names.txt" || printf '%s=%s\r\n' "$folder" "$name" >> "$here/names.txt" ;;
esac

drop_entries
efibootmgr -q -c -d "$disk" -p "$part" -L "Frog's Bootloader" -l "$LOADER"
sync
new=$(entries)
[ -n "$new" ] && efibootmgr | grep -qi "^BootOrder: $new" || fail "the firmware did not keep the boot entry as the first one"
echo "INSTALLED as Boot$new, first in the boot order. The other entries are still there: F7 at power-on."
[ $enrolled = yes ] || { [ -n "$cert" ] && bios_steps || echo "Not signed: this works only while Secure Boot is off."; }
[ ! -d "$ESP/EFI/Microsoft" ] || echo "Windows: have your BitLocker recovery key ready, it may ask for it once."
