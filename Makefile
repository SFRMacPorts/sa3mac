#
# sa3mac - native macOS (SDL2) build of Sonic Advance 3.
#
# This is the only supported target: there is no GBA / Windows / Linux build.
#   make            build ./sa3.sdl
#   make DEBUG=1    unoptimised build with debug info (./sa3_debug.sdl)
#   make tidy       remove build outputs and extracted data
#   make clean      tidy + clean the host tools
#

MAKEFLAGS += --no-print-directory

# Clear the default suffixes
.SUFFIXES:
# Don't delete intermediate files
.SECONDARY:
# Delete files that weren't built properly
.DELETE_ON_ERROR:

SHELL := /bin/bash -o pipefail

# Quotes must remain to ensure that paths with spaces are respected
ROOT_DIR := "$(shell dirname "$(realpath $(firstword $(MAKEFILE_LIST)))")"

### CONFIGURATION ###

DEBUG ?= 0
# Sanitizer builds, each in its own object directory:
#   make asan   -> sa3_asan.sdl   AddressSanitizer + UndefinedBehaviorSanitizer (SANITIZE=asan)
#   make ubsan  -> sa3_ubsan.sdl  UndefinedBehaviorSanitizer only              (SANITIZE=ubsan)
SANITIZE ?= 0

BUILD_NAME := sa3
ifeq ($(DEBUG),1)
  BUILD_NAME := $(BUILD_NAME)_debug
endif
ifneq ($(SANITIZE),0)
  ifeq (,$(filter $(SANITIZE),asan ubsan))
    $(error SANITIZE must be asan or ubsan)
  endif
  BUILD_NAME := $(BUILD_NAME)_$(SANITIZE)
endif

export MACOSX_DEPLOYMENT_TARGET := 11

### TOOLCHAIN ###

CC      ?= cc
CXX     ?= c++
CPP     := $(CC) -E
AS      := $(CC) -c
PYTHON  := $(shell command -v python3 2>/dev/null || echo python3)
FORMAT  := clang-format-13

### TOOLS ###

GFX      := tools/gbagfx/gbagfx
AIF      := tools/aif2pcm/aif2pcm
SCANINC  := tools/scaninc/scaninc
PREPROC  := tools/preproc/preproc
TOOLDIRS := $(dir $(wildcard tools/*/Makefile))

### FILES ###

OBJ_DIR := build/sdl/$(BUILD_NAME)
ROM     := $(BUILD_NAME).sdl
ELF     := $(ROM).elf
MAP     := $(ROM).map

INCLUDE_DIRS         := include extracted/data
INCLUDE_CPP_ARGS     := $(INCLUDE_DIRS:%=-iquote %)
INCLUDE_SCANINC_ARGS := $(INCLUDE_DIRS:%=-I %)

C_SUBDIR   := src
C_BUILDDIR := $(OBJ_DIR)/$(C_SUBDIR)
C_SRCS     := $(shell find $(C_SUBDIR) -name "*.c")
C_OBJS     := $(patsubst $(C_SUBDIR)/%.c,$(C_BUILDDIR)/%.o,$(C_SRCS))

# Game data extracted from the user's own ROM into generated C sources
EXTRACTED_SUBDIR     := extracted/data
EXTRACTED_ASSETS_DIR := extracted/assets
EXTRACTED_BUILDDIR   := $(OBJ_DIR)/$(EXTRACTED_SUBDIR)
EXTRACTED_DATA_NAMES := $(shell $(PYTHON) scripts/extract_assets.py --list)
EXTRACTED_C_SRCS     := $(addprefix $(EXTRACTED_SUBDIR)/,$(addsuffix .c,$(EXTRACTED_DATA_NAMES)))
EXTRACTED_C_OBJS     := $(patsubst $(EXTRACTED_SUBDIR)/%.c,$(EXTRACTED_BUILDDIR)/%.o,$(EXTRACTED_C_SRCS))
EXTRACTOR_SCRIPTS    := scripts/extract_assets.py $(wildcard scripts/extractors/*.py)

# Vendored third-party C sources compiled straight into the binary
# (embedded Lua 5.4 mod runtime; no dlopen / no external runtime dependency).
EXT_LUA_DIR  := ext/lua/src
EXT_BUILDDIR := $(OBJ_DIR)/ext
EXT_C_SRCS   := $(wildcard $(EXT_LUA_DIR)/*.c) ext/stb/sa3_vorbis.c
EXT_C_OBJS   := $(patsubst ext/%.c,$(EXT_BUILDDIR)/%.o,$(EXT_C_SRCS))
EXT_CFLAGS   := -DLUA_USE_C89 -iquote $(EXT_LUA_DIR)

OBJS     := $(C_OBJS) $(EXTRACTED_C_OBJS) $(EXT_C_OBJS)
OBJS_REL := $(patsubst $(OBJ_DIR)/%,%,$(OBJS))

DEFAULT_MOD_ZIPS := mods/100_percent_save.zip mods/all_chao.zip

FORMAT_SRC_PATHS := $(shell find . -name "*.c" ! -path '*/src/data/*' ! -path '*/build/*' ! -path '*/ext/*' ! -path '*/extracted/*')
FORMAT_H_PATHS   := $(shell find . -name "*.h" ! -path '*/build/*' ! -path '*/ext/*' ! -path '*/extracted/*')

### COMPILER / LINKER FLAGS ###

LIBPNG_CFLAGS := $(shell pkg-config --cflags libpng 2>/dev/null)
LIBPNG_LIBS   := $(shell pkg-config --libs libpng 2>/dev/null)
ifeq ($(strip $(LIBPNG_CFLAGS)),)
  LIBPNG_CFLAGS := -I/opt/homebrew/opt/libpng/include
endif
ifeq ($(strip $(LIBPNG_LIBS)),)
  LIBPNG_LIBS := -L/opt/homebrew/opt/libpng/lib -lpng16
endif

CPPFLAGS := $(INCLUDE_CPP_ARGS) $(shell sdl2-config --cflags) $(LIBPNG_CFLAGS) $(EXT_CFLAGS) -D DEBUG=$(DEBUG)
# -fwrapv: the game's fixed-point and RNG arithmetic relies on 32-bit two's-complement wraparound
CFLAGS   := -Wimplicit -Wparentheses -Werror -Wstrict-overflow=1 -Wno-parentheses-equality -Wno-unused-value -fwrapv -x c -S
ifeq ($(DEBUG),1)
  CFLAGS += -g3 -O0
else
  CFLAGS += -O2
endif

LIBS := $(shell sdl2-config --libs) $(LIBPNG_LIBS) -lz -lm

SANITIZE_FLAGS :=
ifneq ($(SANITIZE),0)
  ifeq ($(SANITIZE),asan)
    SANITIZE_FLAGS := -fsanitize=address,undefined -fno-sanitize-recover=address
  else
    SANITIZE_FLAGS := -fsanitize=undefined
  endif
  SANITIZE_FLAGS += -fno-omit-frame-pointer -g
  CFLAGS += $(SANITIZE_FLAGS) -fno-verbose-asm
  ifneq ($(DEBUG),1)
    CFLAGS += -O1
  endif
endif

### SETUP ###

.PHONY: all rom sdl asan ubsan check check-asan check-ubsan extract default_mods tools tool_libs clean clean-tools tidy format check_format $(TOOLDIRS)

# Ensure required directories exist
$(shell mkdir -p $(C_BUILDDIR) $(EXTRACTED_BUILDDIR))

# Prints a sub-command's output while the makefile is being parsed
infoshell = $(foreach line, $(shell $1 | sed "s/ /__SPACE__/g"), $(info $(subst __SPACE__, ,$(line))))

# Build the host tools before building the game; skip dependency scanning otherwise
ifeq (,$(filter-out all rom sdl,$(MAKECMDGOALS)))
ifeq (,$(wildcard baserom_sa3.gba))
  $(error Missing baserom_sa3.gba in $(CURDIR). Please supply a legally obtained Sonic Advance 3 (Europe) ROM matching sa3.sha1 as baserom_sa3.gba)
endif
$(call infoshell, $(MAKE) tools)
MAKE_TOOLS_OUTCOME=$(shell $(MAKE) tools > /dev/null 2>&1 && echo 0 || echo 1)
ifneq ($(MAKE_TOOLS_OUTCOME),0)
  $(error Make tools command failed!)
endif
else
NODEP ?= 1
endif

#### MAIN TARGETS ####

all: rom

rom: $(ROM)

# Kept so `make sdl` and `make PLATFORM=sdl` from older instructions still work
sdl: rom

asan:
	@$(MAKE) SANITIZE=asan rom

ubsan:
	@$(MAKE) SANITIZE=ubsan rom

# Every headless check, on the normal build / on the sanitizer build
check:
	@$(MAKE) rom
	@scripts/run_checks.sh ./$(ROM)

check-asan: asan
	@scripts/run_checks.sh ./sa3_asan.sdl

check-ubsan: ubsan
	@scripts/run_checks.sh ./sa3_ubsan.sdl

extract: tools
	@$(PYTHON) scripts/extract_assets.py --all --out-dir $(EXTRACTED_SUBDIR) --assets-dir $(EXTRACTED_ASSETS_DIR)

tools: $(TOOLDIRS)

tool_libs:
	@$(MAKE) -C tools/_shared CC="$(CC)" CXX="$(CXX)"

$(TOOLDIRS): tool_libs
	@$(MAKE) -C $@ CC="$(CC)" CXX="$(CXX)"

clean: tidy clean-tools

clean-tools:
	@$(foreach tooldir,$(TOOLDIRS),$(MAKE) clean -C $(tooldir);)

tidy:
	$(RM) -r build/* extracted
	$(RM) $(BUILD_NAME)*.elf $(BUILD_NAME)*.map $(BUILD_NAME)*.sdl

#### RECIPES ####

$(ELF): $(OBJS)
	@echo "$(CC) -Wl,-map,$(MAP) <objects> <lib> -o $@"
	@touch $(ROOT_DIR)/$(MAP)
	@cd $(OBJ_DIR) && $(CC) $(SANITIZE_FLAGS) -Wl,-map,$(ROOT_DIR)/$(MAP) $(OBJS_REL) $(LIBS) -o $(ROOT_DIR)/$@

default_mods: $(DEFAULT_MOD_ZIPS)

$(DEFAULT_MOD_ZIPS): scripts/build_default_mods.py mods/100_percent_save/mod.json mods/100_percent_save/patches.json mods/all_chao/mod.json mods/all_chao/patches.json
	@echo "PACK $@"
	@$(PYTHON) scripts/build_default_mods.py

# The game's sound (samples as .wav, voices and songs as .json) is not compiled: the program
# reads these files into RAM when it starts (src/platform/shared/audio/sound_store.c).
SOUND_ASSETS := $(EXTRACTED_ASSETS_DIR)/sound/songs.json

$(SOUND_ASSETS): baserom_sa3.gba $(EXTRACTOR_SCRIPTS)
	@echo "EXTRACT sound files"
	@$(PYTHON) scripts/extract_assets.py --target sound --out-dir $(EXTRACTED_SUBDIR) --assets-dir $(EXTRACTED_ASSETS_DIR)
	@touch $@

$(ROM): $(ELF) $(DEFAULT_MOD_ZIPS) $(SOUND_ASSETS)
	rm -f $@
	cp $< $@
	codesign --force --sign - $@

%.png: ;
%.pal: ;
%.aif: ;

%.4bpp: %.png    ; $(GFX) $< $@
%.gbapal: %.pal  ; $(GFX) $< $@
%.bin.rl: %.bin  ; $(GFX) $< $@
%.bin.lz: %.bin  ; $(GFX) $< $@
%.pcm.bin: %.aif ; $(AIF) $< $@

$(EXTRACTED_SUBDIR)/%.c: baserom_sa3.gba $(EXTRACTOR_SCRIPTS)
	@echo "EXTRACT $@"
	@$(PYTHON) scripts/extract_assets.py --target $* --out-dir $(EXTRACTED_SUBDIR) --assets-dir $(EXTRACTED_ASSETS_DIR)
	@touch $@

$(EXTRACTED_BUILDDIR)/%.o: $(EXTRACTED_SUBDIR)/%.c
	@echo "$(CC) <flags> -o $@ $<"
	@mkdir -p $(dir $@)
	@$(CPP) $(CPPFLAGS) $< -o $(EXTRACTED_BUILDDIR)/$*.i
	@$(PREPROC) $(EXTRACTED_BUILDDIR)/$*.i sdl "" | $(CC) $(CFLAGS) -o $(EXTRACTED_BUILDDIR)/$*.s -
	@$(AS) $(EXTRACTED_BUILDDIR)/$*.s -o $@

$(EXTRACTED_BUILDDIR)/%.d: $(EXTRACTED_SUBDIR)/%.c
	@mkdir -p $(dir $@)
	$(SCANINC) -M $@ $(INCLUDE_SCANINC_ARGS) $<

# Game sources: cpp -> preproc (charmap strings) -> compile -> assemble
$(C_BUILDDIR)/%.o: $(C_SUBDIR)/%.c
	@echo "$(CC) <flags> -o $@ $<"
	@mkdir -p $(dir $@)
	@$(CPP) $(CPPFLAGS) $< -o $(C_BUILDDIR)/$*.i
	@$(PREPROC) $(C_BUILDDIR)/$*.i sdl "" | $(CC) $(CFLAGS) -o $(C_BUILDDIR)/$*.s -
	@$(AS) $(C_BUILDDIR)/$*.s -o $@

# Scan the src dependencies to determine if any dependent files have changed
$(C_BUILDDIR)/%.d: $(C_SUBDIR)/%.c
	@mkdir -p $(dir $@)
	$(SCANINC) -M $@ $(INCLUDE_SCANINC_ARGS) $<

# Vendored ext/ sources (Lua etc.): plain C99, compiled directly without preproc
$(EXT_BUILDDIR)/%.o: ext/%.c
	@echo "$(CC) <ext flags> -o $@ $<"
	@mkdir -p $(dir $@)
	@$(CC) -std=gnu99 -O2 -w $(SANITIZE_FLAGS) $(EXT_CFLAGS) -c $< -o $@

ifneq ($(NODEP),1)
-include $(addprefix $(OBJ_DIR)/,$(C_SRCS:.c=.d))
-include $(addprefix $(OBJ_DIR)/,$(EXTRACTED_C_SRCS:.c=.d))
endif

### FORMATTER ###

format:
	@echo $(FORMAT) -i -style=file "**/*.c" "**/*.h"
	@$(FORMAT) -i --verbose -style=file $(FORMAT_SRC_PATHS) $(FORMAT_H_PATHS)

check_format:
	@echo $(FORMAT) -i -style=file --dry-run --Werror "**/*.c" "**/*.h"
	@$(FORMAT) -i --verbose -style=file --dry-run --Werror $(FORMAT_SRC_PATHS) $(FORMAT_H_PATHS)
