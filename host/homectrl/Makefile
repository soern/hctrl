#  Copyright (C) 2023 Sören Heisrath <forename at surname dot org>
#  This file is part of the homectrl system.

#  The homectrl systems free software; you can redistribute it and/or
#  modify it under the terms of the GNU Lesser General Public
#  License as published by the Free Software Foundation; either
#  version 2.1 of the License, or (at your option) any later version.

#  The homectrl system is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
#  Lesser General Public License for more details.

#  You should have received a copy of the GNU Lesser General Public
#  License along with the GNU C Library; if not, see
#  <https://www.gnu.org/licenses/>.

PROJECTNAME = homectrl

SRC := homectrl.c

LIBS := ../common/
#LIBS += ../../common/


MODULES += ../common
MODULES += ../../common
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

