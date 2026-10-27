AS := sdas8051
LD := sdcc
OBJCOPY := sdobjcopy
BUILD ?= build
CODE_LOC := 0x6f1f
# Preserve 0x7fe0..0x7fff as an all-zero overflow guard.
CODE_SIZE := 0x10c1
CFLAGS := -mmcs51 --model-large --opt-code-size --std-c99 --allow-unsafe-read
CFLAGS += -I. -I../handmade/src --no-xinit-opt
CFLAGS += $(CFLAGS_EXTRA)
LDFLAGS := --code-loc $(CODE_LOC) --code-size $(CODE_SIZE)
# 0x5c00..0x5cff is the explicit 256-byte SPI scratch and 0x5d00..0x5d3f
# is the explicit A24F header. Keep compiler XSEG above both and below the
# retained handoff window at 0x5ff0.
LDFLAGS += --xram-loc 0x5d40 --xram-size 0x2b0 --iram-size 0x100

.PHONY: all research embedded-research clean
all:
	@echo "REFUSED: no release-safe factory-front image is currently proven"
	@false

# 0x3c000 is conditionally opaque while image0 remains valid and image1
# update/full-Flash restore are forbidden. Mask-ROM fallback ownership is not
# public, so this remains compilation/emulator-only and non-installable.
research: CFLAGS += -DFACTORY_FRONT_CONDITIONAL_RESEARCH_SLOT=1 -DRAW_SLOT_BASE=0x03C000UL
research: $(BUILD)/factory_front_loader.bin
	@echo "Built with conditional 0x3c000 research slot; NOFLASH and non-installable"

# Embed a bounded LZSS container in the exact bank0 linker tail rather than
# consuming image1. Use a separate build directory so this proof cannot reuse
# the conditional-slot object file or silently change its pinned identity.
embedded-research:
	$(MAKE) BUILD=build_embedded \
		CFLAGS_EXTRA=-DFACTORY_FRONT_EMBEDDED_RAW=1 \
		build_embedded/factory_front_loader.bin
	@echo "Built with embedded bank0 LZSS RAW; NOFLASH and non-installable"

$(BUILD):
	mkdir -p $@

$(BUILD)/entry.rel: entry.s | $(BUILD)
	$(AS) -l -o -s $<
	mv entry.rel $@
	-mv entry.lst entry.sym $(BUILD)/ 2>/dev/null || true

$(BUILD)/loader.rel: loader.c loader_regs.h \
                     ../handmade/src/factory_front_handoff.h | $(BUILD)
	$(LD) $(CFLAGS) -c $< -o $@

$(BUILD)/factory_front_loader.ihx: $(BUILD)/entry.rel $(BUILD)/loader.rel
	$(LD) $(CFLAGS) $(LDFLAGS) $^ -o $@

$(BUILD)/factory_front_loader.bin: $(BUILD)/factory_front_loader.ihx
	$(OBJCOPY) -I ihex -O binary $< $@
	python3 -c "from pathlib import Path; b=Path('$@').read_bytes(); assert 0 < len(b) <= int('$(CODE_SIZE)', 0); assert b[0] == b[3] == b[6] == b[9] == 2; print(f'factory-front loader: {len(b)} / {int(\"$(CODE_SIZE)\", 0)} bytes (NOFLASH)')"

clean:
	rm -f $(BUILD)/entry.rel $(BUILD)/entry.lst $(BUILD)/entry.sym \
	      $(BUILD)/loader.rel $(BUILD)/loader.asm $(BUILD)/loader.lst \
	      $(BUILD)/loader.sym $(BUILD)/factory_front_loader.ihx \
	      $(BUILD)/factory_front_loader.lk $(BUILD)/factory_front_loader.map \
	      $(BUILD)/factory_front_loader.mem $(BUILD)/factory_front_loader.bin
