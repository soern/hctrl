current_dir = $(dir $(lastword $(MAKEFILE_LIST)))

LIBS += $(current_dir) 
SRC += $(current_dir)/onewire.c
SRC += $(current_dir)/ds18x20.c


