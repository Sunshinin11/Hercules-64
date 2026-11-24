# Disney's Hercules (SCES-00891) - Nintendo 64 Native Port
# Libdragon Build Configuration (Phase 3b)

.DEFAULT_GOAL := all

BUILD_DIR ?= build
export N64_INST ?= C:/msys64/pyrite64-sdk

include $(N64_INST)/include/n64.mk

N64_ROM_TITLE = "DISNEY HERCULES N64"
N64_ROM_SAVETYPE = sram256k
N64_ROM_EXPANSIONPAK = required
N64_MKDFS_ROOT = filesystem

# Trace dispatch flag (0 = off by default, 1 = on)
N64_TRACE_DISPATCH ?= 0

# Optimization -Os and safe compilation flags
N64_CFLAGS += -Os -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -Iinclude -I../versions/SCES-00891/generated_n64 -DN64_TRACE_DISPATCH=$(N64_TRACE_DISPATCH) $(HERC_DEFS)

GEN_DIR  := ../versions/SCES-00891/generated_n64
SRC_DIR  := src
PSYQ_DIR := src/psyq

GEN_SRCS  := $(wildcard $(GEN_DIR)/*.c)
SRC_SRCS  := $(wildcard $(SRC_DIR)/*.c)
PSYQ_SRCS := $(wildcard $(PSYQ_DIR)/*.c)

GEN_OBJS  := $(patsubst $(GEN_DIR)/%.c,$(BUILD_DIR)/gen/%.o,$(GEN_SRCS))
SRC_OBJS  := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/src/%.o,$(SRC_SRCS))
PSYQ_OBJS := $(patsubst $(PSYQ_DIR)/%.c,$(BUILD_DIR)/psyq/%.o,$(PSYQ_SRCS))
ALL_OBJS  := $(SRC_OBJS) $(PSYQ_OBJS) $(GEN_OBJS)

CC  := $(N64_CC)
CXX := $(N64_CXX)
CFLAGS  := $(N64_CFLAGS)

# (medido: -O2 no runtime melhora a GTE em ~8% mas custa ~27 KB de RAM, e o heap livre e de poucas dezenas de KB;
#  por isso o runtime permanece em -Os)

# Funcoes geradas: cpu declarado restrict (nada mais aponta para o CPUState dentro da funcao), assim o compilador pode
# manter os registros do guest em registradores do host entre as escritas na RAM do guest.
$(BUILD_DIR)/gen/overlays_engine1.o: tools/engine1-native.awk include/herc_native_mesh.h

$(BUILD_DIR)/gen/%.o: $(GEN_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "    [CC] $<"
	@sed -E 's/^(void [A-Za-z0-9_]+\(CPUState\*) cpu\)$$/\1 restrict cpu)/' $< > $(BUILD_DIR)/gen/$*.r.c
	@if [ "$*" = "overlays_engine1" ]; then \
	    awk -f tools/engine1-native.awk $(BUILD_DIR)/gen/$*.r.c > $(BUILD_DIR)/gen/$*.native.c && \
	    mv $(BUILD_DIR)/gen/$*.native.c $(BUILD_DIR)/gen/$*.r.c; \
	fi
	$(N64_CC) $(N64_CFLAGS) -c $(BUILD_DIR)/gen/$*.r.c -o $@

# Compila a projecao nativa com os mesmos flags usados na medicao.
$(BUILD_DIR)/src/native_hot.o: N64_CFLAGS += -O2
$(BUILD_DIR)/src/native_hot.o: include/herc_native_mesh.h

$(BUILD_DIR)/src/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "    [CC] $<"
	$(N64_CC) $(N64_CFLAGS) -c $< -o $@

$(BUILD_DIR)/psyq/%.o: $(PSYQ_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "    [CC] $<"
	$(N64_CC) $(N64_CFLAGS) -c $< -o $@

$(BUILD_DIR)/hercules_n64.dfs: $(wildcard $(N64_MKDFS_ROOT)/*)
$(BUILD_DIR)/hercules_n64.elf: $(ALL_OBJS)
hercules_n64.z64: $(BUILD_DIR)/hercules_n64.elf $(BUILD_DIR)/hercules_n64.dfs

# Stable target: only moves to $(BUILD_DIR)/hercules_n64.z64 after 100% successful build
all: hercules_n64.z64
	@mkdir -p $(BUILD_DIR)
	@mv -f hercules_n64.z64 $(BUILD_DIR)/hercules_n64.z64
	@echo "    [ROM] Built stable $(BUILD_DIR)/hercules_n64.z64 successfully"
.PHONY: all

clean:
	rm -rf $(BUILD_DIR) *.z64
.PHONY: clean
