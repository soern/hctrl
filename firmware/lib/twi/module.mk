current_dir := $(dir $(lastword $(MAKEFILE_LIST)))
current_dir := $(current_dir)avr-i2c-library/twi/
$(info adding module $(current_dir))

LIBS += $(current_dir) 
SRC += $(current_dir)/twi_master.c


