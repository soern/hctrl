PROJECTNAME = switchctrl
FW_VER_MINOR := 1
FW_VER_MAJOR := 1

SRC := main.c 
SRC += adc.c
#SRC += time.c
#SRC += debug.c
SRC += ow_temp.c
SRC += switchctrl_homectrl.c


# MODULES := extlib/light_ws2812/light_ws2812_AVR/Light_WS2812

# $LIBS defined through module makefiles, but must be declared here
LIBS :=

MODULES := ../../common 
MODULES += ../lib/1wire
MODULES += ../lib/uart
#MODULES += ../lib/AVR-UART-lib # FSCK that lib
MODULES += ../lib/twi
MODULES += ../common
-include $(patsubst %, %/module.mk, $(MODULES))

# further includes
INCLUDES := ../../common

OBJ := $(patsubst %.c, %.o, $(filter %.c,$(SRC)))
#OBJ = main.o # $(PROJECTNAME).o

# hardware revision 
HWREV         := 0

#
RS485_EN_PIN ?= PC3
RS485_EN_PORT ?= PORTC
RS485_EN_DDR ?= DDRC

RS485_TX_DDR ?= DDRD
RS485_TX_PIN ?= PD1
RS485_TX_PORT ?= PORTD

RS485_RX_DDR ?= DDRD
RS485_RX_PIN ?= PD0
RS485_RX_PORT ?= PORTD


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
DEFS          += -DRS485_EN_PORT=$(RS485_EN_PORT) -DRS485_EN_PIN=$(RS485_EN_PIN) -DRS485_EN_DDR=$(RS485_EN_DDR)
DEFS          += -DRS485_TX_PORT=$(RS485_TX_PORT) -DRS485_TX_PIN=$(RS485_TX_PIN) -DRS485_TX_DDR=$(RS485_TX_DDR)
DEFS          += -DRS485_RX_PORT=$(RS485_RX_PORT) -DRS485_RX_PIN=$(RS485_RX_PIN) -DRS485_RX_DDR=$(RS485_RX_DDR)
LIBPARAMS     :=  $(addprefix -I,$(LIBS))
CFLAGS        += -mmcu=$(MCU_TARGET) $(OPTIMIZE) $(WARNINGS) $(DEFS) -I. $(LIBPARAMS) -I $(INCLUDES)
CFLAGS        += -Wl,-u,vfprintf -lprintf_min
ASFLAGS	      += -mmcu=avr5
LDFLAGS        = -Wl,-Map,$(OUT).map

# External Tools
OBJCOPY       ?= avr-objcopy
OBJDUMP       ?= avr-objdump
# 

#FLASHCMD      ?= avrdude -c arduino -b 115200 -p $(MCU_TARGET) -P /dev/ttyUSB1 -U flash:w:$(OUT).hex
FLASHCMD      ?= avrdude -c usbasp -p $(MCU_TARGET) -U flash:w:$(OUT).hex
ERASECMD      ?= # avrdude -c arduino -b 57600 -p $(MCU_TARGET) -P /dev/ttyUSB0 -e

#############################################################################
# Rules
all: $(OUT).elf lst text eeprom

clean:
	rm -f $(OUT) *.o *.lst *.map *.hex *.bin *.srec
	rm -f $(OBJ)
	rm -f *.srec $(OUT).elf

flash: $(OUT).hex
	$(ERASECMD)
	$(FLASHCMD)

		

#############################################################################
# Building Rules 
$(OUT).elf: $(OBJ)
	$(MCU_CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ #$(LIBS)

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

