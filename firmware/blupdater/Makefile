# blupdater: interim "bootloader" that runs as a normal app (0x0000) and writes the
# BOOT section through the SPM trampoline in the last flash page. See README.md.
PROJECTNAME = blupdater

FW_VER_MINOR := 1
FW_VER_MAJOR := 0

# first staging page (flash page number, 128 B each) and how many pages it may hold.
# the updater image itself must end below STAGE_PAGE*128.
STAGE_PAGE   := 64
STAGE_PAGES  := 33

# page holding the SPM trampoline (flash page number). 255 = last page, in the BLS for every BOOTSZ.
# anything else is a per-node workaround (node 0xB0's historical BL zeroes page 255; see README).
TRAMP_PAGE   ?= 255
TRAMP_ADDR   := $(shell printf '0x%X' $$(( $(TRAMP_PAGE) * 128 )))
TRAMP_LPM    := $(shell printf '0x%X' $$(( $(TRAMP_PAGE) * 128 + 64 )))

SRC := main.c
SRC += ../rs485boot/time.c

LIBS :=

MODULES := ../../common
MODULES += ../lib/uart
-include $(patsubst %, %/module.mk, $(MODULES))

OBJDIR := build
objname = $(subst /,_,$(patsubst %.c,%.o,$(patsubst ../%,%,$(patsubst ../../%,%,$1))))
OBJ := $(foreach s,$(SRC),$(OBJDIR)/$(call objname,$(s)))

HWREV         := 0
OUT           = $(PROJECTNAME)
MCU_TARGET    ?= atmega328p
MCU_CC        ?= avr-gcc
OPTIMIZE      ?= -Os
WARNINGS      ?= -Wall -Winline
DEFS          ?= -DF_CPU=16000000 -DHWREV=$(HWREV) -DFW_VER_MINOR=$(FW_VER_MINOR) -DFW_VER_MAJOR=$(FW_VER_MAJOR)
DEFS          += -DSTAGE_PAGE=$(STAGE_PAGE) -DSTAGE_PAGES=$(STAGE_PAGES) -DTRAMP_PAGE=$(TRAMP_PAGE)
# build/gitver.h carries FW_GIT_HASH; force-included so any TU can use it
DEFS          += -include $(OBJDIR)/gitver.h
# NOT -DIS_BOOTLOADER: the updater wants dbg + ctrl_rst handling from common/
LIBPARAMS     := $(addprefix -I,$(LIBS)) -I../rs485boot
CFLAGS        += -mmcu=$(MCU_TARGET) $(OPTIMIZE) $(WARNINGS) $(DEFS) -I. $(LIBPARAMS) -g
# trampoline lives at a fixed address; the updater only calls it
LDFLAGS       = -Wl,--defsym,tramp_spm=$(TRAMP_ADDR) -Wl,--defsym,tramp_lpm=$(TRAMP_LPM)
LDFLAGS      += -Wl,-Map,$(OUT).map
LDFLAGS      += $(EXTRA_LDFLAGS)

OBJCOPY       ?= avr-objcopy
OBJDUMP       ?= avr-objdump
AVRDUDE       ?= avrdude -c usbasp -p $(MCU_TARGET)

all: $(OUT).bin tramp.bin check

clean:
	rm -rf $(OBJDIR) *.o *.lst *.map *.hex *.bin *.srec *.elf

$(OUT).elf: $(OBJ)
	$(MCU_CC) $(CFLAGS) $(LDFLAGS) -o $@ $^

# gitver.h: firmware git identity. Regenerated on every build, but only
# rewritten when the value changed, so incremental builds stay incremental.
# (A plain -D flag would go stale: objects only rebuild when their .c changes,
# and a commit touching no source would keep the old hash baked in.)
# dirty = tracked changes only; untracked files never count. not a git
# checkout -> 0xFFFFFFFF (unknown).
GITVER := $(OBJDIR)/gitver.h

define RULE
$(OBJDIR)/$(call objname,$(1)): $(1) $(GITVER)
	@mkdir -p $(OBJDIR)
	$(MCU_CC) $(CFLAGS) -c $$< -o $$@
endef
$(foreach s,$(SRC),$(eval $(call RULE,$(s))))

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

$(OUT).bin: $(OUT).elf
	$(OBJCOPY) -j .text -j .data -O binary $< $@
	avr-size --mcu=$(MCU_TARGET) $<

tramp.elf: trampoline.S
	$(MCU_CC) -mmcu=$(MCU_TARGET) $(TRAMP_ASFLAGS) -nostartfiles -nostdlib -Wl,--section-start=.tramp=$(TRAMP_ADDR) \
		-Wl,-e,tramp_spm -o $@ $<

tramp.bin: tramp.elf
	$(OBJCOPY) -j .tramp -O binary $< $@

# hard size/placement assertions: a violation must fail the build, not ship
check: $(OUT).bin tramp.bin
	@test `stat -c%s tramp.bin` -eq 128 || { echo "FAIL: tramp.bin must be exactly 128 B"; exit 1; }
	@test `stat -c%s $(OUT).bin` -le $$(( $(STAGE_PAGE) * 128 )) || { echo "FAIL: updater overlaps staging area"; exit 1; }
	@echo "check ok: updater `stat -c%s $(OUT).bin` B (< $$(( $(STAGE_PAGE) * 128 ))), tramp 128 B @$(TRAMP_ADDR)"

.PHONY: all clean check
