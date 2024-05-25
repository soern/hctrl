PROJECTNAME = test_homectrl_common

SRC :=  test_homectrl_common.c

LIBS ?= 
MODULES := ../common
MODULES += ../host/common

-include $(patsubst %, %/module.mk, $(MODULES))


OBJ := $(patsubst %.c, %.o, $(filter %.c,$(SRC)))


# Default values
OUT           = $(PROJECTNAME)
WARNINGS      ?= -Wall -Winline
LIBPARAMS     := $(addprefix -I,$(LIBS))
CFLAGS        += $(WARNINGS) $(DEFS) -lm -I. $(LIBPARAMS)

all: $(OUT)

clean:
	rm -rf $(OUT) *.o *.lst *.map *.hex *.bin *.srec
	rm -rf *.srec $(OUT).elf

		
#############################################################################
# Building Rules 
$(OUT): #$(OUT)
	gcc $(CFLAGS) $(LDFLAGS) -o $@ $^ $(SRC)

