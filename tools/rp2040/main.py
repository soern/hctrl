# switchctrl switch-test launcher (replaces the broken OLED main.py on the RP2040-Zero).
# Drives all simulated switch rows OPEN at boot so the AVR never sees floating rows,
# then drops to the REPL for control.
import switchsim

switchsim.all_open()
print("switchsim ready, rows =", hex(switchsim.read_rows()))