#!/usr/bin/env bash
# Find where sleep breaks on Linux. Run on the Slide:   sudo bash linux_sleep.sh
# It runs the next test each time. After a hang, start Linux again and run the same command: it goes on from there.
# Every test is written to disk before and after, so a hang shows as a START without a BACK.
# Changes no firmware; a restart undoes every setting.
set -euo pipefail
SYS=${SYS:-/sys} LOG=${LOG:-/var/log/as01-sleep} WAIT=${WAIT:-15}   # SYS, LOG, WAIT, BOOT: only for the test
BOOT=${BOOT:-$(tr -d - < /proc/sys/kernel/random/boot_id)}

die() { echo "STOP: $*" >&2; exit 1; }
put() { echo "$1" > "$SYS/$2" 2>/dev/null || echo "WARN: cannot write $1 to $2"; }

note() {  # one line to the log, then to the disk
  echo "$(date '+%F %T') $*" | tee -a "$LOG/steps.txt"
  sync
}

ec() {  # what uphk.asl wrote to EC RAM B0h-B8h (it outlives a hang), then B9h. Read only.
  modprobe ec_sys 2>/dev/null || true
  note "EC $1 (flag, screen off, standby, low power, wake, C at wake, flag at wake, highest C, s, kept):" \
    "$(od -An -tu1 -j176 -N10 "$SYS/kernel/debug/ec/ec0/io" 2>/dev/null || echo unreadable)"
}

fate() {  # "hang", or how many times this test came back
  awk -v s=" START $1," -v r=" REFUSED $1," -v b=" BACK $1" 'index($0, s) {n++} index($0, r) {n--} substr($0, length($0) - length(b) + 1) == b {ok++}
    END {if (n > ok) print "hang"; else print ok + 0}' "$LOG/steps.txt"
}

state() {
  { echo "--- $1"; grep -H . "$SYS"/power/suspend_stats/* "$SYS"/class/drm/card*-eDP-*/{status,enabled,dpms} \
      "$SYS"/class/backlight/*/{bl_power,brightness}; dmesg | tail -n 1500; } >> "$LOG/state.txt" 2>&1 || true
  sync
}

restore() { put none power/pm_test; }   # d3cold_allowed stays 0 until a restart: a udev rule may have set it for good

run() {
  local name=$1 level=none f
  case $name in
    1*) level=devices; echo "The screen goes black for about 5 seconds and comes back alone." ;;
    2*) level=platform; echo "The screen goes black for about 5 seconds and comes back alone. The fan may stop meanwhile." ;;
    3*) echo "Real sleep for 30 seconds. Press nothing: the clock wakes the computer." ;;
    4*) echo "Real sleep. Wait 30 seconds, then press the power button once, briefly." ;;
  esac
  case $name in
    *ports) echo "This time the PCIe ports stay awake." ;;
    *shallow) echo "This time the processor does not go into its deepest sleep." ;;
  esac
  echo "Still black after one minute: hold the power button to turn off, start Linux, run the same command again."
  read -r -p "Save your work. Enter = start test \"$name\", Ctrl+C = stop. " || true

  grep -qw freeze "$SYS/power/state" || die "this kernel has no s2idle"
  trap restore EXIT
  put 1 power/pm_debug_messages
  put 1 power/pm_print_times
  [ "$level" = none ] || echo "$level" > "$SYS/power/pm_test" || die "cannot set pm_test"
  case $name in
    # A port may sleep only when every device behind it may lose power. Like pcie_port_pm=off, but empty USB4 ports still sleep.
    *ports) for f in "$SYS"/devices/pci*/*:*/*:*/d3cold_allowed; do echo 0 > "$f" || die "cannot keep the PCIe ports awake"; done ;;
    # From Documentation/arch/x86/amd-debugging.rst. Without this driver nothing asks for S0i3. It stays off until a restart.
    *shallow) for f in "$SYS"/bus/platform/drivers/amd_pmc/AMDI*; do
                if [ -e "$f" ]; then basename "$f" > "$SYS/bus/platform/drivers/amd_pmc/unbind" || die "cannot stop amd_pmc"; fi; done ;;
  esac
  note "START $name, boot $BOOT, kernel $(uname -r), $(cat /proc/cmdline 2>/dev/null)"
  case $name in 3*) rtcwake -m freeze -s 30 ;; *) echo freeze > "$SYS/power/state" ;; esac || { note "REFUSED $name, does not count"; state "$name, refused"; die "Linux did not go to sleep. Run it again."; }
  note "BACK $name"
  ec "after $name"
  note "DEEP $(cat "$SYS/power/suspend_stats/last_hw_sleep" 2>/dev/null || echo unknown) us of S0i3 in $name"
  state "$name"
  restore
  sleep "$WAIT"
  note "ALIVE $name"
}

next() {  # prints the next test, or nothing when the answer is complete
  local base how need test result=0
  for base in "1 drivers" "2 firmware" "3 clock" "4 key"; do
    result=$(fate "$base")
    [ "$result" != 0 ] || { echo "$base"; return; }
    [ "$result" != hang ] || break
  done
  # The first test that hangs: again with the ports awake, then without S0i3, until one of them always comes back.
  for how in ports shallow; do
    [ "$result" = hang ] || return 0
    need=3   # one good result can be luck
    for test in "$base $how" "4 key $how"; do
      result=$(fate "$test")
      [ "$result" != hang ] || break
      if [ "$result" -lt $need ]; then echo "$test"; return; fi
      need=1
    done
  done
}

collect() {
  local out id
  out="$PWD/as01-sleep-$(date +%Y%m%d-%H%M%S).tar.gz"
  mkdir -p "$LOG/tables"
  cp "$SYS"/firmware/acpi/tables/{DSDT,SSDT*} "$LOG/tables/" 2>/dev/null || true   # never MSDM: it has the Windows key
  { uname -a; cat /proc/cmdline; grep -H . "$SYS"/power/{mem_sleep,pm_wakeup_irq} "$SYS"/bus/platform/drivers/amd_pmc/AMDI*/smu_* "$SYS"/power/suspend_stats/* \
      "$SYS"/class/dmi/id/bios_version "$SYS"/class/power_supply/*/{type,online,status} "$SYS"/module/amd_pmf/initstate
    # New bytes of the "heartbeat" fix in patches/06-linux-heartbeat/acpi.py
    if LC_ALL=C grep -qa $'M492\xA3\xA3\xA3' "$LOG"/tables/SSDT*; then echo "heartbeat fix: active"
    else echo "heartbeat fix: NOT active"; fi
    sha256sum {/efi,/boot/efi,/boot}/EFI/{AS01/loader.efi,BOOT/BOOTX64.EFI} 2>/dev/null
    efibootmgr
    lspci -nnk; } > "$LOG/system.txt" 2>&1 || true
  dmesg > "$LOG/kernel-now.txt" 2>&1 || true
  for id in $(sed -n 's/.* START .*, boot \([0-9a-f]*\),.*/\1/p' "$LOG/steps.txt" 2>/dev/null | sort -u); do
    journalctl -k -b "$id" --no-pager > "$LOG/kernel-$id.txt" 2>&1 || true
  done
  tar -czf "$out" -C "$(dirname "$LOG")" "$(basename "$LOG")"
  if [ -n "${SUDO_UID:-}" ]; then chown "$SUDO_UID:$SUDO_GID" "$out"; fi
  grep "heartbeat fix" "$LOG/system.txt" || true
  echo "Send this file: $out (it has parts of the system log)"
  echo "To start over: sudo rm -r $LOG"
}

[ $# -eq 0 ] || [ "$*" = log ] || die "use: sudo bash linux_sleep.sh        or, only to pack the log: sudo bash linux_sleep.sh log"
[ "$SYS" != /sys ] || [ "$(id -u)" -eq 0 ] || die "run it with sudo"
[ "$(cat "$SYS/class/dmi/id/board_name" 2>/dev/null)" = AS01 ] || die "this is not an AS01"
mkdir -p "$LOG"
chmod 700 "$LOG"
touch "$LOG/steps.txt"
ec "at start"
if [ $# -eq 0 ]; then
  # The last test began in this same boot and has no BACK: the script was stopped, the computer did not hang.
  last=$(sed -n "s/.* START \(.*\), boot $BOOT,.*/\1/p" "$LOG/steps.txt" | tail -n 1)
  if [ -n "$last" ] && [ "$(fate "$last")" = hang ]; then note "BACK $last"; fi
  while name=$(next); [ -n "$name" ]; do run "$name"; done
fi
collect
