PROJECTNAME = nakkaloader485

FW_VER_MINOR := 2
FW_VER_MAJOR := 0

# timeout in seconds. should be smaller than watchdog timeout (8s)
BL_TIMEOUT_S := 6

SRC := nl485_main.c 
# SRC += time.c


# MODULES := extlib/light_ws2812/light_ws2812_AVR/Light_WS2812

# $LIBS defined through module makefiles, but must be declared here
LIBS :=

MODULES := ../../common 
MODULES += ../lib/uart
MODULES += ../common
-include $(patsubst %, %/module.mk, $(MODULES))


OBJ := $(patsubst %.c, %.o, $(filter %.c,$(SRC)))
#OBJ = main.o # $(PROJECTNAME).o

# hardware revision 
HWREV         := 0
#BOOT_SECTION_START := 0x0

# THE ADDRESS IN THE FUCKING DATASHEET IS A WORD ADDRESS!!!
BOOT_SECTION_START := 0x7000

# HFUSE=0xd9
# LFUSE=0x77

$(info targetboard is $(targetboard))

# XXX somethings's wrong with this comparison below.
ifeq ($(targetboard), relaisctrl)
$(info using targetboard relaisctrl)
RS485_EN_PIN ?= PC0
RS485_EN_PORT ?= PORTC
RS485_EN_DDR ?= DDRC

RS485_TX_DDR ?= DDRD
RS485_TX_PIN ?= PD1
RS485_TX_PORT ?= PORTD

RS485_RX_DDR ?= DDRD
RS485_RX_PIN ?= PD0
RS485_RX_PORT ?= PORTD
else ifeq ($(targetboard), switchctrl)
$(info using targetboard switchctrl)
RS485_EN_PIN ?= PC3
RS485_EN_PORT ?= PORTC
RS485_EN_DDR ?= DDRC

RS485_TX_DDR ?= DDRD
RS485_TX_PIN ?= PD1
RS485_TX_PORT ?= PORTD

RS485_RX_DDR ?= DDRD
RS485_RX_PIN ?= PD0
RS485_RX_PORT ?= PORTD
else
$(info no targetboard parameter specified!)
endif

# Default values
OUT           = $(targetboard)-bootloader
MCU_TARGET    ?= atmega328p
MCU_CC        ?= avr-gcc
MCU_AS	      ?= avr-as
OPTIMIZE      ?= -Os 
WARNINGS      ?= -Wall -Winline
DEFS          ?= -DF_CPU=16000000 -DHWREV=$(HWREV) -DFW_VER_MINOR=$(FW_VER_MINOR) -DFW_VER_MAJOR=$(FW_VER_MAJOR)
DEFS          += -DRS485_EN_PORT=$(RS485_EN_PORT) -DRS485_EN_PIN=$(RS485_EN_PIN) -DRS485_EN_DDR=$(RS485_EN_DDR)
DEFS          += -DRS485_TX_PORT=$(RS485_TX_PORT) -DRS485_TX_PIN=$(RS485_TX_PIN) -DRS485_TX_DDR=$(RS485_TX_DDR)
DEFS          += -DRS485_RX_PORT=$(RS485_RX_PORT) -DRS485_RX_PIN=$(RS485_RX_PIN) -DRS485_RX_DDR=$(RS485_RX_DDR)
DEFS          += -DBL_TIMEOUT_S=$(BL_TIMEOUT_S) -DHOMECTRL_ON_MCU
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
ERASECMD      ?= # avrdude -c arduino -b 57600 -p $(MCU_TARGET) -P /dev/ttyUSB0 -e

#############################################################################
# Rules
all: $(OUT).elf lst text eeprom

clean:
	rm -f -- $(OUT) *.o *.lst *.map *.hex *.bin *.srec
	rm -f -- $(OBJ)
	rm -f -- *.srec $(OUT).elf

flash: $(OUT).hex
	$(ERASECMD)
	$(FLASHCMD)

		

#############################################################################
# Building Rules 
$(OUT).elf: $(OBJ)
	$(MCU_CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ 

%.o: %.c
	$(MCU_CC) $(CFLAGS) -c $< -o $@ 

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
	avr-size -C --mcu=$(MCU_TARGET) $(OUT).elf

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

