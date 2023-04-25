PROJECTNAME = mdrop

SRC := mdrop.c 
SRC += ../common/host_crc8.c

MODULES := ../common
MODULES += ../../common

#MODULES += lib/AVR-UART-lib
-include $(patsubst %, %/module.mk, $(MODULES))


OBJ := $(patsubst %.c, %.o, $(filter %.c,$(SRC)))


# Default values
OUT           = $(PROJECTNAME)
WARNINGS      ?= -Wall -Winline
LIBPARAMS     := $(addprefix -I,$(LIBS))
CFLAGS        += $(WARNINGS) $(DEFS) -lm -lmosquitto -I. $(LIBPARAMS)

all: $(OUT)

clean:
	rm -rf $(OUT) *.o *.lst *.map *.hex *.bin *.srec
	rm -rf *.srec $(OUT).elf

		
#############################################################################
# Building Rules 
$(OUT): #$(OUT)
	gcc $(CFLAGS) $(LDFLAGS) -o $@ $^ $(SRC)

