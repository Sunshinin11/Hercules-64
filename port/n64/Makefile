# Disney's Hercules (SCES-00891) - Nintendo 64 Native Port
# Libdragon Build Configuration (Phase F1 - Dynamic Shared Objects)

.DEFAULT_GOAL := all

BUILD_DIR ?= build
export N64_INST ?= C:/msys64/pyrite64-sdk

include $(N64_INST)/include/n64.mk

N64_ROM_TITLE = "DISNEY HERCULES N64"
N64_ROM_SAVETYPE = sram256k
N64_ROM_EXPANSIONPAK = required
N64_MKDFS_ROOT = filesystem

# Profiling builds can set DIRECT_CALLS=0 so the dispatcher times each function on its own.
DIRECT_CALLS ?= 1
# A/B builds can set NATIVE_GTE=0 to keep the previous projection calls in the images.
NATIVE_GTE ?= 1
# Finer switches for bisection: whole native functions and the per-operation rewrite.
NATIVE_POINTS ?= $(NATIVE_GTE)
NATIVE_OPS ?= $(NATIVE_GTE)
NATIVE_IMAGES ?= overlays_title overlays_engine1 overlays_engine3
ifneq ($(NATIVE_OPS),1)
override HERC_DEFS += -DHERC_LEGACY_GTE
endif

# Trace dispatch flag (0 = off by default, 1 = on)
N64_TRACE_DISPATCH ?= 0

# Optimization -Os and safe compilation flags
# libdragon (n64.mk) liga -ftrivial-auto-var-init=pattern: preenche todo local nao inicializado com 0xFE (memset em cada
# funcao). HERC_AUTOVAR=pattern reproduz a base; o padrao abaixo desliga (medido em A/B).
HERC_AUTOVAR ?= -ftrivial-auto-var-init=uninitialized
N64_CFLAGS += $(HERC_AUTOVAR) -Os -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -Iinclude -I../versions/SCES-00891/generated_n64 -DN64_TRACE_DISPATCH=$(N64_TRACE_DISPATCH) -DHERC_NO_LEGACY_SIGNATURES $(HERC_DEFS)

# Ordem das funcoes para o cache de instrucoes (VR4300: 16 KB, mapeamento direto): listas achadas por simulacao sobre um
# traco do ares-64 (tools/icache_layout/README). HERC_HOT=0 liga na ordem natural do linker.
HERC_HOT ?= 1
HERC_HOT_DIR := tools/icache_layout
ifeq ($(HERC_HOT),1)
ifneq ($(wildcard $(HERC_HOT_DIR)/hot_exe.ld),)
N64_LDFLAGS += --section-ordering-file=$(HERC_HOT_DIR)/hot_exe.ld
$(BUILD_DIR)/hercules_n64.elf: $(HERC_HOT_DIR)/hot_exe.ld
endif
HERC_HOT_FILES := $(wildcard $(HERC_HOT_DIR)/hot_*.ld)
endif

GEN_DIR  := ../versions/SCES-00891/generated_n64
SRC_DIR  := src
PSYQ_DIR := src/psyq

# Codigo base recompilado residente no executavel principal
BASE_GEN_SRCS := $(GEN_DIR)/SCES_008.91_full_00.c $(GEN_DIR)/SCES_008.91_dispatch.c
BASE_GEN_OBJS := $(patsubst $(GEN_DIR)/%.c,$(BUILD_DIR)/gen/%.o,$(BASE_GEN_SRCS))

# As 14 imagens recompiladas que viram DSOs sob demanda
DSO_NAMES := overlays_title \
             overlays_engine1 \
             overlays_engine3 \
             overlays_ov1 \
             overlays_ov2 \
             overlays_ov3 \
             overlays_ov4 \
             overlays_ov5 \
             overlays_ov6 \
             overlays_ov7 \
             overlays_ov8 \
             overlays_ov9 \
             overlays_ov10 \
             overlays_ov11

DSOS      := $(patsubst %,filesystem/%.dso,$(DSO_NAMES))
DSO_OBJS  := $(patsubst %,$(BUILD_DIR)/dso/%.o,$(DSO_NAMES))

SRC_SRCS  := $(wildcard $(SRC_DIR)/*.c)
PSYQ_SRCS := $(wildcard $(PSYQ_DIR)/*.c)

SRC_OBJS  := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/src/%.o,$(SRC_SRCS))
PSYQ_OBJS := $(patsubst $(PSYQ_DIR)/%.c,$(BUILD_DIR)/psyq/%.o,$(PSYQ_SRCS))
ALL_OBJS  := $(SRC_OBJS) $(PSYQ_OBJS) $(BASE_GEN_OBJS)

# Rebuild objects when switching between instrumented and release ROMs.
$(ALL_OBJS) $(DSO_OBJS): $(BUILD_DIR)/herc-build.flags
$(BUILD_DIR)/herc-build.flags: FORCE
	@mkdir -p $(dir $@)
	@printf '%s\n' '$(N64_TRACE_DISPATCH) $(DIRECT_CALLS) $(NATIVE_POINTS) $(NATIVE_OPS) $(NATIVE_IMAGES) $(NATIVE_ONLY) $(HERC_AUTOVAR) $(HERC_SHARED_SPILL) $(HERC_ENTRY_PC0) $(DSO_OPT) $(GPU_OPT) $(HERC_DEFS)' > $@.tmp
	@cmp -s $@.tmp $@ || mv $@.tmp $@
	@rm -f $@.tmp

.PHONY: FORCE
FORCE:


CC  := $(N64_CC)
CXX := $(N64_CXX)
CFLAGS  := $(N64_CFLAGS)

# Funcoes geradas do executavel principal: cpu restrict
$(BUILD_DIR)/gen/%.o: $(GEN_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "    [CC] $<"
	@sed -E 's/^(void [A-Za-z0-9_]+\(CPUState\*) cpu\)$$/\1 restrict cpu)/' $< > $(BUILD_DIR)/gen/$*.r.c
	$(N64_CC) $(N64_CFLAGS) -c $(BUILD_DIR)/gen/$*.r.c -o $@

# Objetos dos DSOs: compilados com -G 0 -DN64_DSO e cpu restrict.
# Aplica ferramentas awk e sed de projecao nativa (engine1), chamadas diretas e registradores locais (todos).
$(BUILD_DIR)/dso/overlays_engine1.o: tools/engine1-native.awk tools/engine1-prims.awk tools/engine1-faceloop.awk include/herc_native_mesh.h
$(BUILD_DIR)/dso/overlays_title.o $(BUILD_DIR)/dso/overlays_engine1.o $(BUILD_DIR)/dso/overlays_engine3.o: tools/native-points.awk tools/gte-rtps.awk

$(BUILD_DIR)/dso/overlays_title.o: tools/title-movies.awk tools/title-test-level.awk tools/title-prims.awk include/herc_movies.h
$(BUILD_DIR)/dso/overlays_ov2.o $(BUILD_DIR)/dso/overlays_ov6.o $(BUILD_DIR)/dso/overlays_ov8.o $(BUILD_DIR)/dso/overlays_ov9.o: tools/ov-prims.awk include/herc_native_mesh.h
$(BUILD_DIR)/dso/overlays_engine3.o: tools/engine3-prims.awk
$(BUILD_DIR)/dso/overlays_title.o $(BUILD_DIR)/dso/overlays_engine3.o: tools/scene-faces.awk tools/scene-quads.awk include/herc_native_mesh.h

$(BUILD_DIR)/dso/%.o: $(GEN_DIR)/%.c tools/direct_calls.awk tools/local_regs.awk
	@mkdir -p $(dir $@)
	@echo "    [DSO_CC] $<"
	@sed -E 's/^(void [A-Za-z0-9_]+\(CPUState\*) cpu\)$$/\1 restrict cpu)/' $< > $(BUILD_DIR)/dso/$*.r.c
	@if [ "$*" = "overlays_engine1" ]; then \
	    awk -v no_cull=$(if $(findstring HERC_NO_NATIVE_CULL,$(HERC_DEFS)),1,0) -f tools/engine1-native.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.native.c && \
	    mv $(BUILD_DIR)/dso/$*.native.c $(BUILD_DIR)/dso/$*.r.c && \
	    awk -v audit=$(if $(findstring HERC_EMIT_AUDIT,$(HERC_DEFS)),1,0) -f tools/engine1-prims.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.prims.c && \
	    mv $(BUILD_DIR)/dso/$*.prims.c $(BUILD_DIR)/dso/$*.r.c && \
	    awk -v no_faceloop=$(if $(findstring HERC_NO_FACELOOP,$(HERC_DEFS)),1,0) -f tools/engine1-faceloop.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.fl.c && \
	    mv $(BUILD_DIR)/dso/$*.fl.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@if [ "$*" = "overlays_title" ]; then \
	    awk -f tools/title-movies.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.movies.c && \
	    mv $(BUILD_DIR)/dso/$*.movies.c $(BUILD_DIR)/dso/$*.r.c && \
	    awk -f tools/title-test-level.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.level.c && \
	    mv $(BUILD_DIR)/dso/$*.level.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@if [ "$*" = "overlays_title" ] || [ "$*" = "overlays_engine3" ]; then \
	    awk -v overlay=$* -f tools/scene-faces.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.faces.c && \
	    mv $(BUILD_DIR)/dso/$*.faces.c $(BUILD_DIR)/dso/$*.r.c && \
	    awk -v overlay=$* -f tools/scene-quads.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.quads.c && \
	    mv $(BUILD_DIR)/dso/$*.quads.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@if [ "$*" = "overlays_title" ]; then \
	    awk -f tools/title-prims.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.prims.c && \
	    mv $(BUILD_DIR)/dso/$*.prims.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@if [ "$*" = "overlays_ov2" ] || [ "$*" = "overlays_ov6" ] || [ "$*" = "overlays_ov8" ] || [ "$*" = "overlays_ov9" ]; then \
	    awk -v overlay=$* -f tools/ov-prims.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.prims.c && \
	    mv $(BUILD_DIR)/dso/$*.prims.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@if [ "$*" = "overlays_engine3" ]; then \
	    awk -f tools/engine3-prims.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.prims.c && \
	    mv $(BUILD_DIR)/dso/$*.prims.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@if [ "$(NATIVE_POINTS)" != "0" ] && { [ "$*" = "overlays_title" ] || [ "$*" = "overlays_engine1" ] || [ "$*" = "overlays_engine3" ]; }; then \
	    awk -v overlay=$* -f tools/native-points.awk $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.points.c && \
	    mv $(BUILD_DIR)/dso/$*.points.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@if [ "$(NATIVE_OPS)" != "0" ] && echo " $(NATIVE_IMAGES) " | grep -q " $* "; then \
	    awk -v only=$(NATIVE_ONLY) -f tools/gte-rtps.awk $(BUILD_DIR)/dso/$*.r.c $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.rtps.c && \
	    mv $(BUILD_DIR)/dso/$*.rtps.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@if [ "$(DIRECT_CALLS)" != "0" ]; then \
	    awk -v HERC_ENTRY_PC0=$(HERC_ENTRY_PC0) -f tools/direct_calls.awk $(BUILD_DIR)/dso/$*.r.c $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.direct.c && \
	    mv $(BUILD_DIR)/dso/$*.direct.c $(BUILD_DIR)/dso/$*.r.c; \
	fi
	@awk -v SHARED_SPILL=$(HERC_SHARED_SPILL) -f tools/local_regs.awk $(BUILD_DIR)/dso/$*.r.c $(BUILD_DIR)/dso/$*.r.c > $(BUILD_DIR)/dso/$*.local.c && \
	    mv $(BUILD_DIR)/dso/$*.local.c $(BUILD_DIR)/dso/$*.r.c
	$(N64_CC) $(N64_CFLAGS) -G 0 -DN64_DSO $(DSO_OPT) -c $(BUILD_DIR)/dso/$*.r.c -o $@

# Regra de link dos 14 DSOs para a pasta filesystem/
$(DSOS): filesystem/%.dso: $(BUILD_DIR)/dso/%.o $(N64_LIBDIR)/dso.ld $(HERC_HOT_FILES)
	$(eval DSO_ELF=$(BUILD_DIR)/dso_elf/$*.elf)
	@mkdir -p $(dir $@)
	@mkdir -p $(dir $(DSO_ELF))
	@echo "    [DSO] $@"
	$(N64_LD) $(N64_DSOLDFLAGS) $(if $(wildcard $(HERC_HOT_DIR)/hot_$*.ld),$(if $(filter 1,$(HERC_HOT)),--section-ordering-file=$(HERC_HOT_DIR)/hot_$*.ld)) -Map=$(basename $(DSO_ELF)).map -o $(DSO_ELF) $(filter %.o, $^)
	$(N64_SIZE) -G $(DSO_ELF)
	$(N64_DSO) -o $(dir $@) -c $(N64_ROM_DSOCOMPRESS) $(DSO_ELF)
	$(N64_SYM) --all $(DSO_ELF) $@.sym

# Compila a projecao nativa com os mesmos flags usados na medicao.
$(BUILD_DIR)/src/native_hot.o: N64_CFLAGS += -O2
$(BUILD_DIR)/src/herc_faceloop.o: N64_CFLAGS += -O2
$(BUILD_DIR)/src/herc_faceloop.o: include/herc_native_mesh.h
# Caminho de desenho (lista nativa de OT -> RDP): otimizacao propria, medida em A/B (GPU_OPT=-Os reproduz a base).
GPU_OPT ?= -Os
# Otimizacao dos DSOs recompilados (codigo do jogo): vazio = -Os da base.
DSO_OPT ?=
# 1 = saidas frias das chamadas diretas saltam para uma cauda unica de spill por funcao (codigo menor, mesma semantica).
HERC_SHARED_SPILL ?= 1
# 1 = chamada direta ao prologo de uma funcao passa cpu->pc = 0 (pula o switch de continuacao do chamado).
HERC_ENTRY_PC0 ?= 1
$(BUILD_DIR)/psyq/libgpu.o: N64_CFLAGS += $(GPU_OPT)
$(BUILD_DIR)/src/native_hot.o: include/herc_native_mesh.h
$(BUILD_DIR)/src/trampoline.o: include/image_signatures.h

$(BUILD_DIR)/src/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "    [CC] $<"
	$(N64_CC) $(N64_CFLAGS) -c $< -o $@

$(BUILD_DIR)/psyq/libgpu.o: include/herc_native_mesh.h include/herc_texture_atlas.h include/herc_texture_store.h include/herc_osd_prof.h
$(BUILD_DIR)/psyq/libetc.o: include/herc_osd_prof.h
$(BUILD_DIR)/src/texture_atlas.o: include/herc_texture_atlas.h include/herc_texture_store.h
$(BUILD_DIR)/src/texture_store.o: include/herc_texture_store.h
$(BUILD_DIR)/src/movies.o $(BUILD_DIR)/psyq/libgpu.o: include/herc_movies.h
$(BUILD_DIR)/src/sound.o $(BUILD_DIR)/src/movies.o $(BUILD_DIR)/psyq/libsnd.o $(BUILD_DIR)/psyq/libspu.o $(BUILD_DIR)/psyq/libetc.o $(BUILD_DIR)/psyq/libcd.o: include/herc_sound.h

$(BUILD_DIR)/psyq/%.o: $(PSYQ_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "    [CC] $<"
	$(N64_CC) $(N64_CFLAGS) -c $< -o $@

# Arquivo .externs gerado a partir dos 14 DSOs (exporta os simbolos necessarios)
$(BUILD_DIR)/hercules_n64.externs: $(DSOS)
	@mkdir -p $(dir $@)
	@echo "    [DSOEXTERN] $@"
	$(N64_DSOEXTERN) -o $@ $^

# ELF principal: linka com -Wl,-T"hercules_n64.externs" via regra %.elf do n64.mk
$(BUILD_DIR)/hercules_n64.elf: $(ALL_OBJS) $(BUILD_DIR)/hercules_n64.externs

# Tabela de simbolos para dynamic linking dos DSOs no runtime
$(BUILD_DIR)/hercules_n64.msym: $(BUILD_DIR)/hercules_n64.elf $(BUILD_DIR)/hercules_n64.externs
	@mkdir -p $(dir $@)
	@echo "    [MSYM] $@"
	$(N64_DSOMSYM) -e "$(BUILD_DIR)/hercules_n64.externs" "$(BUILD_DIR)/hercules_n64.elf" $@

# DragonFS: empacota os arquivos de filesystem/ incluindo os 14 DSOs
DFS_MEDIA := $(sort $(wildcard $(N64_MKDFS_ROOT)/* $(N64_MKDFS_ROOT)/*/*))
$(BUILD_DIR)/herc-assets.list: FORCE
	@mkdir -p $(dir $@)
	$(file >$@.tmp)$(foreach f,$(DFS_MEDIA),$(file >>$@.tmp,$(f)))
	@cmp -s $@.tmp $@ || mv $@.tmp $@
	@rm -f $@.tmp

$(BUILD_DIR)/hercules_n64.dfs: $(DSOS) $(DFS_MEDIA) $(BUILD_DIR)/herc-assets.list
	@mkdir -p $(dir $@)
	@echo "    [DFS] $@"
	$(N64_MKDFS) $@ "$(N64_MKDFS_ROOT)" >/dev/null

# ROM z64: n64tool empacota ELF, DFS e MSYM
hercules_n64.z64: $(BUILD_DIR)/hercules_n64.elf $(BUILD_DIR)/hercules_n64.dfs $(BUILD_DIR)/hercules_n64.msym

# Stable target: only moves to $(BUILD_DIR)/hercules_n64.z64 after 100% successful build
all: hercules_n64.z64
	@mkdir -p $(BUILD_DIR)
	@mv -f hercules_n64.z64 $(BUILD_DIR)/hercules_n64.z64
	@echo "    [ROM] Built stable $(BUILD_DIR)/hercules_n64.z64 successfully"
.PHONY: all

clean:
	rm -rf $(BUILD_DIR) *.z64 filesystem/*.dso filesystem/*.dso.sym
.PHONY: clean
