current_dir = $(dir $(lastword $(MAKEFILE_LIST)))
$(info adding module $(current_dir))

LIBS := $(LIBS) $(current_dir)
SRC += $(current_dir)homectrl_common.c

