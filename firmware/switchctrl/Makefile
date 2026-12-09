PROJECTNAME = switchctrl
FW_VER_MINOR := 2
FW_VER_MAJOR := 1

SRC := main.c 
SRC += adc.c
SRC += time.c
#SRC += debug.c
SRC += ow_temp.c
SRC += twi_temp.c
SRC += homectrl.c



# $LIBS defined through module makefiles, but must be declared here
LIBS :=

MODULES := ../../common 
MODULES += ../lib/1wire
#MODULES += lib/uart
#MODULES += ../lib/AVR-UART-lib # FSCK that lib
MODULES += ../lib/uart
MODULES += ../lib/twi
MODULES += ../lib/bme280
-include $(patsubst %, %/module.mk, $(MODULES))


# Per-project object dir: module objects are compiled with project-specific
# -D flags (e.g. -DHOMECTRL_SNIFF_FOREIGN). Sharing one in-tree object with
# e.g. rs485boot (-DIS_BOOTLOADER) silently contaminates whichever image is
# linked second. Everything lands under $(OBJDIR)/, module sources flattened
# with their path prefix so names stay unique.
OBJDIR := build
objname = $(subst /,_,$(patsubst %.c,%.o,$(patsubst ../%,%,$(patsubst ../../%,%,$1))))
OBJ := $(foreach s,$(SRC),$(OBJDIR)/$(call objname,$(s)))

# hardware revision 
HWREV         := 0


# HFUSE=0xd9
# LFUSE=0x77

# Default values
OUT           = $(PROJECTNAME)
MCU_TARGET    ?= atmega328p
MCU_CC        ?= avr-gcc
MCU_AS	      ?= avr-as
OPTIMIZE      ?= -Os
WARNINGS      ?= -Wall -Winline
DEFS          ?= -DF_CPU=16000000 -DHWREV=$(HWREV) -DUART_RX_BUFFER_SIZE=16 -DUART_TX_BUFFER_SIZE=32
DEFS          +=  -DFW_VER_MINOR=$(FW_VER_MINOR) -DFW_VER_MAJOR=$(FW_VER_MAJOR)
# neighbour bootloader traffic holdback; only this firmware wants it
DEFS          +=  -DHOMECTRL_SNIFF_FOREIGN
# build/gitver.h carries FW_GIT_HASH; force-included so any TU can use it
DEFS          +=  -include $(OBJDIR)/gitver.h
LIBPARAMS     :=  $(addprefix -I,$(LIBS))
CFLAGS        += -mmcu=$(MCU_TARGET) $(OPTIMIZE) $(WARNINGS) $(DEFS) -I. $(LIBPARAMS)
ASFLAGS	      += -mmcu=avr5
LDFLAGS        = -Wl,-Map,$(OUT).map

# External Tools
OBJCOPY       ?= avr-objcopy
OBJDUMP       ?= avr-objdump
# 

#FLASHCMD      ?= avrdude -c arduino -b 115200 -p $(MCU_TARGET) -P /dev/ttyUSB1 -U flash:w:$(OUT).hex
FLASHCMD      ?= avrdude -c arduino -b 57600 -p $(MCU_TARGET) -P /dev/ttyUSB1 -U flash:w:$(OUT).hex
ERASECMD      ?= # avrdude -c arduino -b 57600 -p $(MCU_TARGET) -P /dev/ttyUSB0 -e

#############################################################################
# Rules
all: $(OUT).elf lst text eeprom

clean:
	rm -rf $(OBJDIR)
	rm -f $(OUT) *.lst *.map *.hex *.bin *.srec
	rm -f $(OUT).elf
	rm -f $(SRC:.c=.o)  # legacy in-tree objects from pre-OBJDIR builds

flash: $(OUT).hex
	$(ERASECMD)
	$(FLASHCMD)

		

#############################################################################
# Building Rules 
$(OBJDIR):
	mkdir -p $(OBJDIR)

# gitver.h: firmware git identity. Regenerated on every build, but only
# rewritten when the value changed, so incremental builds stay incremental.
# (A plain -D flag would go stale: objects only rebuild when their .c changes,
# and a commit touching no source would keep the old hash baked in.)
# dirty = tracked changes only; untracked files never count. not a git
# checkout -> 0xFFFFFFFF (unknown).
GITVER := $(OBJDIR)/gitver.h

$(GITVER):
	@mkdir -p $(OBJDIR)
	@h=$$(git rev-parse --short=8 HEAD 2>/dev/null || true); \
	if [ -n "$$h" ]; then \
		v=$$((0x$$h)); \
		if [ -n "$$(git status --porcelain --untracked-files=no)" ]; then \
			v=$$(( (v & 0xFFFFFFF0) | 0xC )); \
		fi; \
	else \
		v=4294967295; \
	fi; \
	printf '#define FW_GIT_HASH 0x%08XU\n' $$v > $(GITVER).tmp; \
	cmp -s $(GITVER).tmp $(GITVER) 2>/dev/null || mv $(GITVER).tmp $(GITVER); \
	rm -f $(GITVER).tmp

$(OUT).elf: $(OBJ) | $(OBJDIR)
	$(MCU_CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ #$(LIBS)

define obj_rule
$(OBJDIR)/$(call objname,$1): $1 $(GITVER) | $(OBJDIR)
	$$(MCU_CC) $$(CFLAGS) -c $$< -o $$@
endef
$(foreach s,$(SRC),$(eval $(call obj_rule,$(s))))

%.o: %.S
	$(MCU_AS) $(ASFLAGS) -o $@ $<

lst: $(OUT).lst

%.lst: %.elf
	$(OBJDUMP) -h -S $< > $@

# Rules for building the .text rom images
text: hex bin srec

hex:  $(OUT).hex
bin:  $(OUT).bin
srec: $(OUT).srec

%.hex: %.elf
	$(OBJCOPY) -j .text -j .data -O ihex $< $@

%.srec: %.elf
	$(OBJCOPY) -j .text -j .data -O srec $< $@

%.bin: %.elf
	$(OBJCOPY) -j .text -j .data -O binary $< $@

# Rules for building the .eeprom rom images

eeprom: ehex ebin esrec

ehex:  $(OUT)_eeprom.hex
ebin:  $(OUT)_eeprom.bin
esrec: $(OUT)_eeprom.srec

%_eeprom.hex: %.elf
	$(OBJCOPY) -j .eeprom --change-section-lma .eeprom=0 -O ihex $< $@

%_eeprom.srec: %.elf
	$(OBJCOPY) -j .eeprom --change-section-lma .eeprom=0 -O srec $< $@

%_eeprom.bin: %.elf
	$(OBJCOPY) -j .eeprom --change-section-lma .eeprom=0 -O binary $< $@

