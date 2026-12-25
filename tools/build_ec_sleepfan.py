#!/usr/bin/env python3
"""Build an EC image with two fan fixes. Read AGENTS.md sections 5.10 and 8 before flashing.

  build_ec_sleepfan.py ec/ITE_Eii_00_AS01_A_V02001B.T6.bin OUT.bin

1. Fan off in Modern Standby. The host sets EC RAM 0xB0 (XDATA 0x04B0) to 5Ah when the OS
enters standby and to 0 on exit (tools/acpifix/uphk.asl). While it is set, the EC keeps the
main fan PWM (0x1804) at 0. This runs before the vendor routine, so a manual fan mode set by
software (0x91C8 = A5h) cannot keep the fan on. There is no cool-down wait. The only exception
is an emergency, for programs that keep running in standby: at HOT degrees the fan runs at full
speed until the chip is below COOL. It uses EC RAM 0x6B only, so it cannot help when that sensor
does not answer (it then reads 0). On exit the EC puts the previous speed back, because
the vendor routine does not touch the PWM in manual mode. So that a crash in standby cannot
leave the fan off in the next session, the EC clears the flag itself when the machine is off
and in the routine that also ends ACPI mode (0xC462). With the flag clear the image behaves
like the vendor's. The other two PWM routines are not touched.

2. Fan broken after a low battery. At 15 % or less without a charger the vendor code changes
the shared PWM setup (0x180B, 0x180C) to blink a battery light on pin A1 and never changes
it back. The light now stays steady instead. Same two bytes as
https://github.com/cpmetz/ayaneo-slide-fan-fix
"""
from hashlib import sha256
from pathlib import Path
import sys

STOCK = "c710986f9f89c84d27d386f3b618adbe53659239e55519199f7c3f138f4282cb"
FLAG, SPEED, MAGIC = 0x04B0, 0x04B9, 0x5A  # SPEED: PWM to put back after standby, 0 = none
HOT, COOL = 90, 75  # degrees C, chosen by us, not vendor values
HELPER = bytes.fromhex(
    "9000b0 e0 6401 6007"               # XDATA 00B0 == 1 (machine on): check the flag
    f"e4 90{FLAG:04x} f0 8036"          # machine off: clear the flag, go to "awake"
    f"90{FLAG:04x} e0 64{MAGIC:02x} 702e"  # no standby flag: go to "awake"
    "901804 e0 600e"                    # standby, fan already off: go to "off"
    f"90{SPEED:04x} e0 7011"            # fan on with a speed kept: emergency, go to "running"
    f"901804 e0 90{SPEED:04x} f0"       # first pass: keep the speed
    f"90046b e0 c3 94{HOT:02x} 8007"    # off: carry = below HOT, go to "set"
    f"90046b e0 c3 94{COOL:02x}"        # running: carry = below COOL
    "74ff 5001 e4 901804 f0 22"         # set: full speed, or 0 on carry
    f"90{SPEED:04x} e0 6009"            # awake, nothing kept: vendor routine
    f"901804 f0 e4 90{SPEED:04x} f0"    # put the speed back once
    "02a5d4"                            # vendor routine
)
# Fifth image, now on a real machine: no emergency.
HELPER_V5 = bytes.fromhex(
    "9000b0 e0 6401 6007"               # XDATA 00B0 == 1 (machine on): check the flag
    f"e4 90{FLAG:04x} f0 8018"          # machine off: clear the flag, go to "awake"
    f"90{FLAG:04x} e0 64{MAGIC:02x} 7010"  # no standby flag: go to "awake"
    "901804 e0 6009"                    # standby, fan already off: return
    f"90{SPEED:04x} f0 e4 901804 f0"    # keep the speed, fan off
    "22"
    f"90{SPEED:04x} e0 6009"            # awake, nothing kept: vendor routine
    f"901804 f0 e4 90{SPEED:04x} f0"    # put the speed back once
    "02a5d4"                            # vendor routine
)
RESET = bytes.fromhex(f"e4 90{FLAG:04x} f0 02fb7c")  # clear the flag, then the call that was replaced
AT = 0xFCEE
# (file offset = CODE address in bank 0, old bytes, new bytes, reason)
BATTERY = (0xA019, bytes.fromhex("4002"), bytes.fromhex("0000"), "low battery: no JC to the PWM setup change")


def patches(helper):
    reset_at = AT + len(helper)
    return [
        (0xA2B4, bytes.fromhex("02a5d4"), bytes.fromhex(f"02{AT:04x}"), "fan task: LJMP main fan -> LJMP helper"),
        (AT, b"\xff" * len(helper), helper, "helper in unused bank 0 space"),
        (reset_at, b"\xff" * len(RESET), RESET, "clear the standby flag"),
        (0xC464, bytes.fromhex("12fb7c"), bytes.fromhex(f"12{reset_at:04x}"), "end of ACPI mode: also clear the standby flag"),
        BATTERY,
    ]


PATCHES, PATCHES_V5 = patches(HELPER), patches(HELPER_V5)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def build(image, patches=PATCHES):
    require(len(image) == 0x20000, "expected 131072 bytes")
    require(sha256(image).hexdigest() == STOCK, "input is not the vendor EC image V02001B")
    out = bytearray(image)
    for at, old, new, _ in patches:
        require(len(old) == len(new) and image[at:at + len(old)] == old, f"old bytes differ at {at:#x}")
        out[at:at + len(new)] = new
    return bytes(out)


def main(argv):
    require(len(argv) == 3, __doc__)
    source, target = Path(argv[1]), Path(argv[2])
    out = build(source.read_bytes())
    with target.open("xb") as file:  # refuses to overwrite
        file.write(out)
    for at, old, new, why in PATCHES:
        print(f"{at:#07x}  {old.hex()} -> {new.hex()}  {why}")
    print("input ", STOCK)
    print("output", sha256(out).hexdigest())


if __name__ == "__main__":
    try:
        main(sys.argv)
    except (ValueError, OSError) as error:
        sys.exit(f"ERROR: {error}")
