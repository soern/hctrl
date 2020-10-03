current_dir = $(dir $(lastword $(MAKEFILE_LIST)))
$(info adding module $(current_dir))

LIBS += $(dir $(lastword $(MAKEFILE_LIST)))
SRC += $(current_dir)/onewire.c
SRC += $(current_dir)/ds18x20.c


