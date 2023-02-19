current_dir = $(dir $(lastword $(MAKEFILE_LIST)))
$(info adding module $(current_dir))

## XXX this is overwriting previous LIBS params, WTF??
# LIBS += $(current_dir)
LIBS := $(LIBS) $(current_dir)
SRC += $(current_dir)host_crc8.c


