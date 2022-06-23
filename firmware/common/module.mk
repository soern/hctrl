current_dir := $(dir $(lastword $(MAKEFILE_LIST)))
$(info adding module $(current_dir))

#uncommented below line on 2022-06-20
#LIBS += $(dir $(lastword $(MAKEFILE_LIST)))
LIBS += $(current_dir) 
#SRC += $(current_dir)/homectrl_fw_common.c
SRC += $(current_dir)/time.c


