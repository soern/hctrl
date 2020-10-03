current_dir := $(dir $(lastword $(MAKEFILE_LIST)))
$(info adding module $(current_dir))

LIBS += $(dir $(lastword $(MAKEFILE_LIST)))
SRC += $(current_dir)/uart.c


