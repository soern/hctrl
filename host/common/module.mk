current_dir := $(dir $(lastword $(MAKEFILE_LIST)))
$(info adding module $(current_dir))

LIBS += $(current_dir)
SRC += $(current_dir)/host_crc8.c

$(info new SRC param $(SRC))

