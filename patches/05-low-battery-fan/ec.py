"""Fan broken after a low battery. Loaded by tools/build_ec.py.

At 15 % or less without a charger the vendor code changes the shared PWM setup (0x180B, 0x180C)
to blink a battery light on pin A1 and never changes it back. The light now stays steady instead.
Same two bytes as https://github.com/cpmetz/ayaneo-slide-fan-fix
"""

PATCHES = [
    (0xA019, bytes.fromhex("4002"), bytes.fromhex("0000"), "low battery: no JC to the PWM setup change"),
]
