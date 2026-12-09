PROJECTNAME = nakkaloader485

FW_VER_MINOR := 3
FW_VER_MAJOR := 1

# timeout in seconds
BL_TIMEOUT_S := 10

SRC := nl485_main.c 
SRC += time.c



# $LIBS defined through module makefiles, but must be declared here
LIBS :=

MODULES := ../../common 
MODULES += ../lib/uart
-include $(patsubst %, %/module.mk, $(MODULES))


# Per-project object dir: module objects are compiled with project-specific
# -D flags (here -DIS_BOOTLOADER). Sharing one in-tree object with e.g.
# switchctrl silently contaminates whichever image is linked second.
# Everything lands under $(OBJDIR)/, module sources flattened with their
# path prefix so names stay unique.
OBJDIR := build
objname = $(subst /,_,$(patsubst %.c,%.o,$(patsubst ../%,%,$(patsubst ../../%,%,$1))))
OBJ := $(foreach s,$(SRC),$(OBJDIR)/$(call objname,$(s)))

# hardware revision 
HWREV         := 0
#BOOT_SECTION_START := 0x0

# THE ADDRESS IN THE FUCKING DATASHEET IS A WORD ADDRESS!!!
BOOT_SECTION_START := 0x7000

# HFUSE=0xd9
# LFUSE=0x77

# Default values
OUT           = $(PROJECTNAME)
$(info OUT is $(OUT))
MCU_TARGET    ?= atmega328p
MCU_CC        ?= avr-gcc
MCU_AS	      ?= avr-as
OPTIMIZE      ?= -Os 
WARNINGS      ?= -Wall -Winline
DEFS          ?= -DF_CPU=16000000 -DHWREV=$(HWREV) -DFW_VER_MINOR=$(FW_VER_MINOR) -DFW_VER_MAJOR=$(FW_VER_MAJOR)
DEFS          += -DBL_TIMEOUT_S=$(BL_TIMEOUT_S)
DEFS          += -DIS_BOOTLOADER=1
LIBPARAMS     :=  $(addprefix -I,$(LIBS))
CFLAGS        += -mmcu=$(MCU_TARGET) $(OPTIMIZE) $(WARNINGS) $(DEFS) -I. $(LIBPARAMS) -g
CFLAGS        += -DBOOT_SECTION_START=$(BOOT_SECTION_START)
#ASFLAGS	      += -mmcu=avr5
ASFLAGS	      += -mmcu=$(MCU_TARGET)
LDFLAGS       =  -Wl,--section-start=.text=$(BOOT_SECTION_START) 
LDFLAGS       += -Wl,-Map,$(OUT).map

# External Tools
OBJCOPY       ?= avr-objcopy
OBJDUMP       ?= avr-objdump
# 

###FLASHCMD      ?= avrdude -c arduino -b 115200 -p $(MCU_TARGET) -P /dev/ttyUSB1 -U flash:w:$(OUT).hex
#FLASHCMD      ?= avrdude -c arduino -b 57600 -p $(MCU_TARGET) -P /dev/ttyUSB1 -U flash:w:$(OUT).hex
FLASHCMD      ?= avrdude -c usbasp -p $(MCU_TARGET) -U flash:w:$(OUT).hex
AVRDUDE       ?= avrdude -c usbasp -p $(MCU_TARGET)
ERASECMD      ?= # avrdude -c arduino -b 57600 -p $(MCU_TARGET) -P /dev/ttyUSB0 -e

#############################################################################
# Rules
all: $(OUT).elf lst text eeprom check variant

clean:
	rm -rf $(OBJDIR)
	rm -f $(OUT) *.lst *.map *.hex *.bin *.srec
	rm -f $(OUT).elf
	rm -f $(SRC:.c=.o)  # legacy in-tree objects from pre-OBJDIR builds

# the last flash page (0x7F80) belongs to the blupdater's SPM trampoline and must
# never be part of a BL image; the image must also fit the chosen BOOTSZ window.
# a violation fails the build instead of shipping a brick.
BLS_LIMIT := 0x7F80
check: $(OUT).bin
	@sz=`stat -c%s $(OUT).bin`; end=$$(( $(BOOT_SECTION_START) + sz )); \
	 test $$end -le $$(( $(BLS_LIMIT) )) || { echo "FAIL: BL ends at $$end, past $(BLS_LIMIT) (trampoline page)"; exit 1; }; \
	 echo "check ok: BL $$sz B at $(BOOT_SECTION_START)..$$end"

# per-base binary for the host-side BOOTSZ -> image selection (tools/blupdate.py)
variant: $(OUT).bin
	cp $(OUT).bin $(OUT)_$(BOOT_SECTION_START).bin

flash: $(OUT).hex
	$(ERASECMD)
	$(FLASHCMD)

# dump all three fuse bytes at once (old avrdude lacks the virtual 'fuse'
# type, so list them individually): lfuse hfuse efuse
readfuses:
	$(AVRDUDE) -U lfuse:r:-:h -U hfuse:r:-:h -U efuse:r:-:h

		

#############################################################################
# Building Rules 
$(OBJDIR):
	mkdir -p $(OBJDIR)

$(OUT).elf: $(OBJ) | $(OBJDIR)
	$(MCU_CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ 

define obj_rule
$(OBJDIR)/$(call objname,$1): $1 | $(OBJDIR)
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
#map:  $(OUT).map
bin:  $(OUT).bin
srec: $(OUT).srec

%.hex: %.elf
	$(OBJCOPY) -j .text -j .data -O ihex $< $@
	avr-size --mcu=$(MCU_TARGET) $(OUT).elf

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

