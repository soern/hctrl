# RP2040-Zero switch simulator for switchctrl testing.
#
# Drives the AVR switch-matrix ROWS (push-pull, user-approved):
#   GP15 = PD3 = swstat bit0
#   GP14 = PD4 = swstat bit1
#   GP8  = PD5 = swstat bit2   (no AVR pull-up)
#   GP7  = PD6 = swstat bit3
# Convention: 1 = row HIGH = switch open, 0 = row LOW = switch pressed (active-low).
#
# SAFETY: rows PD3/PD4/PD6 have 5V AVR pull-ups. RP2040 GPIOs are NOT 5V tolerant,
# so these pins must NEVER be left as Hi-Z inputs -- they are driven as outputs at
# import time. Do not add code that sets them to Pin.IN.
from machine import Pin

_ROW_GPIOS = (15, 14, 8, 7)  # index = swstat bit position (bit0..bit3)
_rows = [Pin(gp, Pin.OUT) for gp in _ROW_GPIOS]


def set_pattern(p):
    """Set all rows: p bit0=PD3 .. bit3=PD6; 1=open(HIGH), 0=pressed(LOW)."""
    for i, pin in enumerate(_rows):
        pin.value((p >> i) & 1)


def press_bit(n):
    """Press row n (drive LOW), all other rows open (HIGH)."""
    set_pattern(0xF & ~(1 << n))


def all_open():
    set_pattern(0xF)


def read_rows():
    """Read back driven state: bit0=PD3 .. bit3=PD6 (1=HIGH)."""
    p = 0
    for i, pin in enumerate(_rows):
        if pin.value():
            p |= 1 << i
    return p


# Deterministic state from the moment this module loads (safety, see above).
all_open()