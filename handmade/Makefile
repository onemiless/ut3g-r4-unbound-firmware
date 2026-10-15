# Handmade firmware Makefile

# Compiler and tools
CC = sdcc
AS = sdas8051

# Compiler flags
# SDCC 4.6.0 crashes in the peephole assembler while compiling the inline
# 8051 PCIe loops in pcie_pio.h.  Keep the normal optimizer, but do not run
# --peep-asm; master uses the same stable setting.
CFLAGS = -mmcs51 --model-small --opt-code-speed --allow-unsafe-read
CFLAGS += --std-c99
CFLAGS += -I$(SRC_DIR)
CFLAGS += --no-xinit-opt
CFLAGS += $(CFLAGS_EXTRA)

# Memory model settings
LDFLAGS = --code-loc 0x0000 --code-size 0x10000
# Place SDCC's auto-XDATA segment in the chip's low CM RAM. The USB4 lane-bond
# path can stall on the 0x88xx scratch area once the tunnel is active, while
# 0x0B60-0x0BFF stays valid and clear of the mailbox/FSM state.
LDFLAGS += --xram-loc 0x0B60 --xram-size 0xA0
LDFLAGS += --iram-size 0x100

# Directories
SRC_DIR = src
BUILD_DIR = build
OBJ_DIR = $(BUILD_DIR)/obj

# Source files
CRT0_SRC = $(SRC_DIR)/crt0.s
C_SRCS = $(SRC_DIR)/main.c

# Object files
CRT0_OBJ = $(OBJ_DIR)/crt0.rel
C_OBJS = $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.rel,$(C_SRCS))
OBJS = $(CRT0_OBJ) $(C_OBJS)

# Output files
TARGET = $(BUILD_DIR)/firmware
HEX = $(TARGET).ihx
BIN = $(TARGET).bin

# Bench-only Native runtime image. It bypasses automatic persona selection so
# Windows/Linux USB4 bring-up can qualify Native independently. No installer or
# persistent target consumes this image.
NATIVE_ONLY_MAIN_OBJ = $(OBJ_DIR)/main_native_only.rel
NATIVE_ONLY_TARGET = $(BUILD_DIR)/firmware_native_only
NATIVE_ONLY_HEX = $(NATIVE_ONLY_TARGET).ihx
NATIVE_ONLY_BIN = $(NATIVE_ONLY_TARGET).bin
NATIVE_ONLY_WRAPPED = $(BUILD_DIR)/firmware_native_only_wrapped.bin

# Relocated Native-only userfw for the already-qualified recovery bootstub.
# It preserves the bootstub recovery window and is packaged without an updater.
NATIVE_USERFW_MAIN_OBJ = $(OBJ_DIR)/main_userfw_native_only.rel
NATIVE_USERFW_TARGET = $(BUILD_DIR)/firmware_userfw_native_only
NATIVE_USERFW_HEX = $(NATIVE_USERFW_TARGET).ihx
NATIVE_USERFW_BIN = $(NATIVE_USERFW_TARGET).bin
NATIVE_USERFW_IMAGE = $(BUILD_DIR)/firmware_userfw_native_only.a24f

# Relocated automatic dual-persona userfw for the single 127A development
# unit. The installed recovery bootstub remains unchanged; this target only
# changes the A24F userfw slot and contains no flasher.
DUAL_USERFW_MAIN_OBJ = $(OBJ_DIR)/main_userfw_dual.rel
DUAL_USERFW_TARGET = $(BUILD_DIR)/firmware_userfw_dual
DUAL_USERFW_HEX = $(DUAL_USERFW_TARGET).ihx
DUAL_USERFW_BIN = $(DUAL_USERFW_TARGET).bin
DUAL_USERFW_IMAGE = $(BUILD_DIR)/firmware_userfw_dual.a24f

# Relocated C3XL RAW-only recovery image. It keeps the qualified RAW/hotplug
# path while excluding the unselected Native/PD/USB4 implementation. This is
# deliberately a separate NOFLASH target so the stable recovery build remains
# reproducible byte-for-byte.
RAW_ONLY_USERFW_MAIN_OBJ = $(OBJ_DIR)/main_userfw_raw_only.rel
RAW_ONLY_USERFW_TARGET = $(BUILD_DIR)/firmware_userfw_raw_only
RAW_ONLY_USERFW_HEX = $(RAW_ONLY_USERFW_TARGET).ihx
RAW_ONLY_USERFW_BIN = $(RAW_ONLY_USERFW_TARGET).bin
RAW_ONLY_USERFW_IMAGE = $(BUILD_DIR)/firmware_userfw_raw_only.a24f

# Isolated RAW data plane used behind the exact factory-front loader. On a
# confirmed physical detach it immediately returns ownership while the cable
# is absent. This target is an offline A24F artifact, not directly flashable.
FACTORY_FRONT_RAW_MAIN_OBJ = $(OBJ_DIR)/main_factory_front_raw.rel
FACTORY_FRONT_RAW_TARGET = $(BUILD_DIR)/firmware_factory_front_raw
FACTORY_FRONT_RAW_HEX = $(FACTORY_FRONT_RAW_TARGET).ihx
FACTORY_FRONT_RAW_BIN = $(FACTORY_FRONT_RAW_TARGET).bin
FACTORY_FRONT_RAW_IMAGE = $(BUILD_DIR)/firmware_factory_front_raw.a24f
FACTORY_FRONT_RAW_VERSION ?= ffraw-front-v1
FACTORY_FRONT_RAW_LDFLAGS = --code-loc 0x2430 --code-size 0x4AEF
FACTORY_FRONT_RAW_LDFLAGS += --xram-loc 0x0B60 --xram-size 0xA0 --iram-size 0x100

# Recovery-only relocated build. The proven bootstub copies this body to CODE
# 0x2400 and forwards hardware vectors to the relocated vector table.
USERFW_VERSION ?= dpv1-$(shell git rev-parse --short=8 HEAD)
USERFW_CRT0_SRC = $(SRC_DIR)/crt0_userfw.s
USERFW_CRT0_OBJ = $(OBJ_DIR)/crt0_userfw.rel
USERFW_MAIN_OBJ = $(OBJ_DIR)/main_userfw.rel
USERFW_TARGET = $(BUILD_DIR)/firmware_userfw
USERFW_HEX = $(USERFW_TARGET).ihx
USERFW_BIN = $(USERFW_TARGET).bin
USERFW_IMAGE = $(BUILD_DIR)/firmware_userfw.a24f
USERFW_LDFLAGS = --code-loc 0x2430 --code-size 0xDBD0
USERFW_LDFLAGS += --xram-loc 0x0B60 --xram-size 0xA0 --iram-size 0x100

NOIRQ_MAIN_OBJ = $(OBJ_DIR)/main_userfw_noirq.rel
NOIRQ_TARGET = $(BUILD_DIR)/firmware_userfw_noirq
NOIRQ_HEX = $(NOIRQ_TARGET).ihx
NOIRQ_BIN = $(NOIRQ_TARGET).bin
NOIRQ_IMAGE = $(BUILD_DIR)/firmware_userfw_noirq.a24f

NOCANON_MAIN_OBJ = $(OBJ_DIR)/main_userfw_nocanon.rel
NOCANON_TARGET = $(BUILD_DIR)/firmware_userfw_nocanon
NOCANON_HEX = $(NOCANON_TARGET).ihx
NOCANON_BIN = $(NOCANON_TARGET).bin
NOCANON_IMAGE = $(BUILD_DIR)/firmware_userfw_nocanon.a24f

PROBE_MAIN_OBJ = $(OBJ_DIR)/recovery_probe_minimal.rel
PROBE_TARGET = $(BUILD_DIR)/recovery_probe_minimal
PROBE_HEX = $(PROBE_TARGET).ihx
PROBE_BIN = $(PROBE_TARGET).bin
PROBE_IMAGE = $(BUILD_DIR)/recovery_probe_minimal.a24f

USB_PROBE_MAIN_OBJ = $(OBJ_DIR)/recovery_probe_usb.rel
USB_PROBE_TARGET = $(BUILD_DIR)/recovery_probe_usb
USB_PROBE_HEX = $(USB_PROBE_TARGET).ihx
USB_PROBE_BIN = $(USB_PROBE_TARGET).bin
USB_PROBE_IMAGE = $(BUILD_DIR)/recovery_probe_usb.a24f

USB_HIGH_PROBE_TARGET = $(BUILD_DIR)/recovery_probe_usb_high
USB_HIGH_PROBE_HEX = $(USB_HIGH_PROBE_TARGET).ihx
USB_HIGH_PROBE_BIN = $(USB_HIGH_PROBE_TARGET).bin
USB_HIGH_PROBE_IMAGE = $(BUILD_DIR)/recovery_probe_usb_high.a24f
USB_HIGH_PROBE_LDFLAGS = --code-loc 0x9000 --code-size 0x7000
USB_HIGH_PROBE_LDFLAGS += --xram-loc 0x0B60 --xram-size 0xA0 --iram-size 0x100

.PHONY: all clean flash wrapped uflash nflash noflash native-only-noflash native-only-userfw-noflash dual-userfw-noflash raw-only-userfw-noflash factory-front-raw-noflash userfw recovery-probe-minimal recovery-probe-usb recovery-probe-usb-high recovery-probe-full-noirq recovery-probe-full-nocanon

all: $(BIN)
	@echo "Built: $(BIN)"
	@ls -la $(BIN)

# Create directories
$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Assemble startup code
$(CRT0_OBJ): $(CRT0_SRC) | $(OBJ_DIR)
	$(AS) -l -o -s $<
	mv $(SRC_DIR)/crt0.rel $(CRT0_OBJ)
	-mv $(SRC_DIR)/crt0.lst $(OBJ_DIR)/ 2>/dev/null || true
	-mv $(SRC_DIR)/crt0.sym $(OBJ_DIR)/ 2>/dev/null || true

$(USERFW_CRT0_OBJ): $(USERFW_CRT0_SRC) | $(OBJ_DIR)
	$(AS) -l -o -s $<
	mv $(SRC_DIR)/crt0_userfw.rel $@
	-mv $(SRC_DIR)/crt0_userfw.lst $(OBJ_DIR)/ 2>/dev/null || true
	-mv $(SRC_DIR)/crt0_userfw.sym $(OBJ_DIR)/ 2>/dev/null || true

# Compile C sources. Header deps generated as a side effect via `sdcc -MM`
# (one extra preprocessor pass; SDCC has no -MMD/-MD).
$(OBJ_DIR)/%.rel: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@
	@$(CC) $(CFLAGS) -MM $< 2>/dev/null | sed 's|^[^:]*:|$@:|' > $(OBJ_DIR)/$*.d

$(USERFW_MAIN_OBJ): $(SRC_DIR)/main.c $(SRC_DIR)/event_trace.h \
                    $(SRC_DIR)/event_trace.inc $(SRC_DIR)/hotplug_shadow.h \
                    $(SRC_DIR)/hotplug_shadow.inc $(SRC_DIR)/raw_runtime.inc \
                    $(SRC_DIR)/reset_domain.inc $(SRC_DIR)/recovery_handoff.h \
                    $(SRC_DIR)/recovery_handoff.inc | $(OBJ_DIR)
	$(CC) $(CFLAGS) -DRECOVERY_USERFW=1 -c $< -o $@

$(NATIVE_ONLY_MAIN_OBJ): $(SRC_DIR)/main.c $(SRC_DIR)/native_runtime.inc \
                         $(SRC_DIR)/attach_supervisor.inc | $(OBJ_DIR)
	$(CC) $(CFLAGS) -DNATIVE_ONLY_DIAGNOSTIC=1 -c $< -o $@

$(NATIVE_USERFW_MAIN_OBJ): $(SRC_DIR)/main.c $(SRC_DIR)/native_runtime.inc \
                           $(SRC_DIR)/recovery_handoff.inc | $(OBJ_DIR)
	$(CC) $(CFLAGS) -DRECOVERY_USERFW=1 -DNATIVE_ONLY_DIAGNOSTIC=1 -c $< -o $@

$(DUAL_USERFW_MAIN_OBJ): $(SRC_DIR)/main.c $(SRC_DIR)/event_trace.h \
                         $(SRC_DIR)/hotplug_shadow.h $(SRC_DIR)/hotplug_shadow.inc \
                         $(SRC_DIR)/usb4_state.h $(SRC_DIR)/pd.h $(SRC_DIR)/usb4.h \
                         $(SRC_DIR)/native_runtime.inc $(SRC_DIR)/attach_supervisor.inc \
                         $(SRC_DIR)/raw_runtime.inc $(SRC_DIR)/reset_domain.inc \
                         $(SRC_DIR)/native_failure_journal.h \
                         $(SRC_DIR)/native_failure_journal.inc \
                         $(SRC_DIR)/recovery_handoff.h $(SRC_DIR)/recovery_handoff.inc | $(OBJ_DIR)
	$(CC) $(CFLAGS) -DRECOVERY_USERFW=1 -DRECOVERY_DUAL_PERSONA=1 -c $< -o $@

$(RAW_ONLY_USERFW_MAIN_OBJ): $(SRC_DIR)/main.c $(SRC_DIR)/boot_mode.h \
                             $(SRC_DIR)/boot_mode.inc $(SRC_DIR)/event_trace.h \
                             $(SRC_DIR)/event_trace.inc $(SRC_DIR)/hotplug_shadow.h \
                             $(SRC_DIR)/hotplug_shadow.inc $(SRC_DIR)/raw_runtime.inc \
                             $(SRC_DIR)/reset_domain.h $(SRC_DIR)/reset_domain.inc \
                             $(SRC_DIR)/recovery_handoff.h $(SRC_DIR)/recovery_handoff.inc \
                             $(SRC_DIR)/recovery_raw_canonical.inc $(SRC_DIR)/usb.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -DRECOVERY_USERFW=1 -DRECOVERY_RAW_ONLY=1 -c $< -o $@
	@$(CC) $(CFLAGS) -DRECOVERY_USERFW=1 -DRECOVERY_RAW_ONLY=1 -MM $< \
		2>/dev/null | sed 's|^[^:]*:|$@:|' > $(RAW_ONLY_USERFW_MAIN_OBJ:.rel=.d)

$(FACTORY_FRONT_RAW_MAIN_OBJ): $(SRC_DIR)/main.c $(SRC_DIR)/boot_mode.h \
                               $(SRC_DIR)/boot_mode.inc $(SRC_DIR)/event_trace.h \
                               $(SRC_DIR)/event_trace.inc $(SRC_DIR)/hotplug_shadow.h \
                               $(SRC_DIR)/hotplug_shadow.inc $(SRC_DIR)/raw_runtime.inc \
                               $(SRC_DIR)/reset_domain.h $(SRC_DIR)/reset_domain.inc \
                               $(SRC_DIR)/recovery_handoff.h $(SRC_DIR)/recovery_handoff.inc \
                               $(SRC_DIR)/recovery_raw_canonical.inc $(SRC_DIR)/usb.h \
                               $(SRC_DIR)/factory_front_handoff.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) -DRECOVERY_USERFW=1 -DRECOVERY_RAW_ONLY=1 \
		-DFACTORY_FRONT_CHAINLOAD_RAW=1 -c $< -o $@

-include $(C_OBJS:.rel=.d) $(RAW_ONLY_USERFW_MAIN_OBJ:.rel=.d)

# Link object files to Intel HEX
$(HEX): $(OBJS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(LDFLAGS) $(OBJS) -o $@

# Convert Intel HEX to binary
$(BIN): $(HEX)
	@echo "Converting HEX to BIN..."
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	elif command -v sdobjcopy > /dev/null 2>&1; then \
		sdobjcopy -I ihex -O binary $< $@; \
	else \
		python3 -c "import sys; \
data = bytearray(0x10000); \
for line in open('$<'): \
    if line[0] != ':': continue; \
    n = int(line[1:3], 16); \
    addr = int(line[3:7], 16); \
    t = int(line[7:9], 16); \
    if t == 0: \
        for i in range(n): \
            data[addr+i] = int(line[9+i*2:11+i*2], 16); \
open('$@', 'wb').write(bytes(data).rstrip(b'\x00'))"; \
	fi

$(USERFW_HEX): $(USERFW_CRT0_OBJ) $(USERFW_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USERFW_LDFLAGS) $^ -o $@

$(USERFW_BIN): $(USERFW_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	elif command -v sdobjcopy > /dev/null 2>&1; then \
		sdobjcopy -I ihex -O binary $< $@; \
	else \
		echo "No Intel-HEX objcopy implementation found"; exit 1; \
	fi
	@sz=$$(stat -f %z $@ 2>/dev/null || stat -c %s $@); \
	 echo "Relocated userfw body: $$sz bytes (budget 49088)"; \
	 test $$sz -le 49088

$(USERFW_IMAGE): $(USERFW_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< --version $(USERFW_VERSION) --output $@

userfw: $(USERFW_IMAGE)

$(NATIVE_ONLY_HEX): $(CRT0_OBJ) $(NATIVE_ONLY_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -o $@

$(NATIVE_ONLY_BIN): $(NATIVE_ONLY_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	elif command -v sdobjcopy > /dev/null 2>&1; then \
		sdobjcopy -I ihex -O binary $< $@; \
	else \
		echo "No Intel-HEX objcopy implementation found"; exit 1; \
	fi

$(NATIVE_ONLY_WRAPPED): $(NATIVE_ONLY_BIN)
	@python3 -c "import pathlib,zlib; p=pathlib.Path('$<'); body=p.read_bytes(); pathlib.Path('$@').write_bytes(len(body).to_bytes(4,'little')+body+b'\xA5'+bytes([sum(body)&255])+zlib.crc32(body).to_bytes(4,'little'))"

native-only-noflash: $(NATIVE_ONLY_WRAPPED)
	@python3 ../scripts/build_native_only_noflash.py \
		--development-board-serial AAAABBBC127A \
		--acknowledge-repurpose-serial AAAABBBC127A

$(NATIVE_USERFW_HEX): $(USERFW_CRT0_OBJ) $(NATIVE_USERFW_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USERFW_LDFLAGS) $^ -o $@

$(NATIVE_USERFW_BIN): $(NATIVE_USERFW_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	elif command -v sdobjcopy > /dev/null 2>&1; then \
		sdobjcopy -I ihex -O binary $< $@; \
	else \
		echo "No Intel-HEX objcopy implementation found"; exit 1; \
	fi
	@sz=$$(stat -f %z $@ 2>/dev/null || stat -c %s $@); \
	 echo "Relocated Native-only userfw body: $$sz bytes (budget 49088)"; \
	 test $$sz -le 49088

$(NATIVE_USERFW_IMAGE): $(NATIVE_USERFW_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< \
		--version native-only-$(shell git rev-parse --short=8 HEAD) --output $@

native-only-userfw-noflash: $(NATIVE_USERFW_IMAGE)
	@python3 ../scripts/build_native_userfw_noflash.py \
		--development-board-serial AAAABBBC127A \
		--acknowledge-repurpose-serial AAAABBBC127A

$(DUAL_USERFW_HEX): $(USERFW_CRT0_OBJ) $(DUAL_USERFW_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USERFW_LDFLAGS) $^ -o $@

$(DUAL_USERFW_BIN): $(DUAL_USERFW_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	elif command -v sdobjcopy > /dev/null 2>&1; then \
		sdobjcopy -I ihex -O binary $< $@; \
	else \
		echo "No Intel-HEX objcopy implementation found"; exit 1; \
	fi
	@sz=$$(stat -f %z $@ 2>/dev/null || stat -c %s $@); \
	 echo "Relocated automatic-dual userfw body: $$sz bytes (budget 49088)"; \
	 test $$sz -le 49088

$(DUAL_USERFW_IMAGE): $(DUAL_USERFW_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< \
		--version dual-auto-$(shell git rev-parse --short=8 HEAD) --output $@

dual-userfw-noflash: $(DUAL_USERFW_IMAGE)
	@python3 ../scripts/build_auto_dual_127a_noflash.py \
		--current-full /Users/mile/Desktop/mo-op/artifacts/UT3G_127A_IDENTITY_READONLY_20260828/UT3G_P25Q21H_raw_verified.bin \
		--userfw $(DUAL_USERFW_IMAGE) \
		--output $(BUILD_DIR)/UT3G_127A_AUTO_DUAL_NOFLASH

$(RAW_ONLY_USERFW_HEX): $(USERFW_CRT0_OBJ) $(RAW_ONLY_USERFW_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USERFW_LDFLAGS) $^ -o $@

$(RAW_ONLY_USERFW_BIN): $(RAW_ONLY_USERFW_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	elif command -v sdobjcopy > /dev/null 2>&1; then \
		sdobjcopy -I ihex -O binary $< $@; \
	else \
		echo "No Intel-HEX objcopy implementation found"; exit 1; \
	fi
	@sz=$$(stat -f %z $@ 2>/dev/null || stat -c %s $@); \
	 echo "Relocated RAW-only userfw body: $$sz bytes (hard gate 16384)"; \
	 test $$sz -le 16384

$(RAW_ONLY_USERFW_IMAGE): $(RAW_ONLY_USERFW_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< \
		--version raw-only-$(shell git rev-parse --short=8 HEAD) --output $@

raw-only-userfw-noflash: $(RAW_ONLY_USERFW_IMAGE)
	@echo "NOFLASH RAW-only artifact: $(RAW_ONLY_USERFW_IMAGE)"

$(FACTORY_FRONT_RAW_HEX): $(USERFW_CRT0_OBJ) $(FACTORY_FRONT_RAW_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(FACTORY_FRONT_RAW_LDFLAGS) $^ -o $@

$(FACTORY_FRONT_RAW_BIN): $(FACTORY_FRONT_RAW_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	elif command -v sdobjcopy > /dev/null 2>&1; then \
		sdobjcopy -I ihex -O binary $< $@; \
	else \
		echo "No Intel-HEX objcopy implementation found"; exit 1; \
	fi
	@sz=$$(stat -f %z $@ 2>/dev/null || stat -c %s $@); \
	 echo "Factory-front RAW body: $$sz bytes (loader boundary 19231)"; \
	 test $$sz -le 19231

$(FACTORY_FRONT_RAW_IMAGE): $(FACTORY_FRONT_RAW_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< \
		--version $(FACTORY_FRONT_RAW_VERSION) --output $@

factory-front-raw-noflash: $(FACTORY_FRONT_RAW_IMAGE)
	@echo "Built isolated factory-front RAW A24F: $(FACTORY_FRONT_RAW_IMAGE) (NOFLASH)"

$(NOIRQ_MAIN_OBJ): $(SRC_DIR)/main.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -DRECOVERY_USERFW=1 -DRECOVERY_DIAG_NO_INTERRUPTS=1 \
		-DRECOVERY_DIAG_NO_CANONICAL=1 -DRECOVERY_DIAG_STOP_AFTER_REATTACH=1 \
		-c $< -o $@

$(NOIRQ_HEX): $(USERFW_CRT0_OBJ) $(NOIRQ_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USERFW_LDFLAGS) $^ -o $@

$(NOIRQ_BIN): $(NOIRQ_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	else \
		sdobjcopy -I ihex -O binary $< $@; \
	fi

$(NOIRQ_IMAGE): $(NOIRQ_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< --version probe-stop-reattach-v1 --output $@

recovery-probe-full-noirq: $(NOIRQ_IMAGE)

$(NOCANON_MAIN_OBJ): $(SRC_DIR)/main.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -DRECOVERY_USERFW=1 -DRECOVERY_DIAG_NO_CANONICAL=1 -c $< -o $@

$(NOCANON_HEX): $(USERFW_CRT0_OBJ) $(NOCANON_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USERFW_LDFLAGS) $^ -o $@

$(NOCANON_BIN): $(NOCANON_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	else \
		sdobjcopy -I ihex -O binary $< $@; \
	fi

$(NOCANON_IMAGE): $(NOCANON_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< --version probe-full-nocanon-v1 --output $@

recovery-probe-full-nocanon: $(NOCANON_IMAGE)

$(PROBE_MAIN_OBJ): $(SRC_DIR)/recovery_probe_minimal.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(PROBE_HEX): $(USERFW_CRT0_OBJ) $(PROBE_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USERFW_LDFLAGS) $^ -o $@

$(PROBE_BIN): $(PROBE_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	else \
		sdobjcopy -I ihex -O binary $< $@; \
	fi

$(PROBE_IMAGE): $(PROBE_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< --version probe-minimal-v1 --output $@

recovery-probe-minimal: $(PROBE_IMAGE)

$(USB_PROBE_MAIN_OBJ): $(SRC_DIR)/recovery_probe_usb.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(USB_PROBE_HEX): $(USERFW_CRT0_OBJ) $(USB_PROBE_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USERFW_LDFLAGS) $^ -o $@

$(USB_PROBE_BIN): $(USB_PROBE_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	else \
		sdobjcopy -I ihex -O binary $< $@; \
	fi

$(USB_PROBE_IMAGE): $(USB_PROBE_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< --version probe-usb-v1 --output $@

recovery-probe-usb: $(USB_PROBE_IMAGE)

$(USB_HIGH_PROBE_HEX): $(USERFW_CRT0_OBJ) $(USB_PROBE_MAIN_OBJ) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(USB_HIGH_PROBE_LDFLAGS) $^ -o $@

$(USB_HIGH_PROBE_BIN): $(USB_HIGH_PROBE_HEX)
	@if command -v objcopy > /dev/null 2>&1; then \
		objcopy -I ihex -O binary $< $@; \
	else \
		sdobjcopy -I ihex -O binary $< $@; \
	fi

$(USB_HIGH_PROBE_IMAGE): $(USB_HIGH_PROBE_BIN) ../scripts/pack_userfw.py
	@python3 ../scripts/pack_userfw.py --body $< --version probe-usb-high-v1 --output $@

recovery-probe-usb-high: $(USB_HIGH_PROBE_IMAGE)

# Add ASM2464 firmware wrapper (body_len + body + magic + checksum + crc)
$(BUILD_DIR)/firmware_wrapped.bin: $(BIN)
	@echo "Wrapping firmware with ASM2464 header..."
	@python3 -c "\
import zlib; \
body = open('$<', 'rb').read(); \
body_len = len(body).to_bytes(4, 'little'); \
checksum = bytes([sum(body) & 0xFF]); \
crc = zlib.crc32(body).to_bytes(4, 'little'); \
magic = bytes([0xA5]); \
open('$@', 'wb').write(body_len + body + magic + checksum + crc)"
	@echo "Built: $@"
	@ls -la $@

wrapped: $(BUILD_DIR)/firmware_wrapped.bin

noflash: $(BUILD_DIR)/firmware_wrapped.bin
	@python3 ../scripts/build_dual_persona_noflash.py \
		--development-board-serial AAAABBBC127A \
		--acknowledge-repurpose-serial AAAABBBC127A

uflash nflash flash:
	@echo "Persistent flashing is disabled on the unvalidated dual-persona branch."
	@echo "Build the NOFLASH evidence package and complete every hardware gate first."
	@false

# Clean build artifacts
clean:
	rm -rf $(BUILD_DIR)
	rm -f $(SRC_DIR)/*.asm $(SRC_DIR)/*.lst $(SRC_DIR)/*.sym
	rm -f $(SRC_DIR)/*.rel $(SRC_DIR)/*.rst $(SRC_DIR)/*.map
	rm -f *.lk *.mem *.map
