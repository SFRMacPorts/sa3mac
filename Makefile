#
# sa3mac - native macOS (SDL2) build of Sonic Advance 3.
#
# This is the only supported target: there is no GBA / Windows / Linux build.
#   make            build ./sa3 (arm64, macOS 13+, Metal)
#   make DEBUG=1    unoptimised build with debug info (./sa3_debug)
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
#   make asan   -> sa3_asan       AddressSanitizer + UndefinedBehaviorSanitizer (SANITIZE=asan)
#   make ubsan  -> sa3_ubsan      UndefinedBehaviorSanitizer only              (SANITIZE=ubsan)
#   make tsan   -> sa3_tsan       ThreadSanitizer                              (SANITIZE=tsan)
SANITIZE ?= 0

BUILD_NAME := sa3
ifeq ($(DEBUG),1)
  BUILD_NAME := $(BUILD_NAME)_debug
endif
ifneq ($(SANITIZE),0)
  ifeq (,$(filter $(SANITIZE),asan ubsan tsan))
    $(error SANITIZE must be asan, ubsan, or tsan)
  endif
  BUILD_NAME := $(BUILD_NAME)_$(SANITIZE)
endif

export MACOSX_DEPLOYMENT_TARGET := 13
ARCH_FLAGS := -arch arm64

### TOOLCHAIN ###

CC      ?= cc
CXX     ?= c++
CPP     := $(CC) -E
AS      := $(CC) -c
PYTHON  := $(shell command -v python3 2>/dev/null || echo python3)
FORMAT  := clang-format-13

### TOOLS ###

SCANINC  := tools/scaninc/scaninc
PREPROC  := tools/preproc/preproc
TOOLDIRS := $(dir $(wildcard tools/*/Makefile))

### FILES ###

OBJ_DIR := build/sdl/$(BUILD_NAME)
ROM     := $(BUILD_NAME)
ELF     := $(ROM).elf
MAP     := $(ROM).map

INCLUDE_DIRS         := include
INCLUDE_CPP_ARGS     := $(INCLUDE_DIRS:%=-iquote %)
INCLUDE_SCANINC_ARGS := $(INCLUDE_DIRS:%=-I %)

C_SUBDIR   := src
C_BUILDDIR := $(OBJ_DIR)/$(C_SUBDIR)
C_SRCS     := $(shell find $(C_SUBDIR) -name "*.c")
C_OBJS     := $(patsubst $(C_SUBDIR)/%.c,$(C_BUILDDIR)/%.o,$(C_SRCS))

# Optional manual legacy extraction target directory (runtime extraction uses CExtractor into vanilla/)
EXTRACTED_ASSETS_DIR := extracted/assets

# Vendored third-party C sources compiled straight into the binary
# (embedded Lua 5.4 mod runtime; no dlopen / no external runtime dependency).
EXT_LUA_DIR  := ext/lua/src
EXT_BUILDDIR := $(OBJ_DIR)/ext
EXT_C_SRCS   := $(wildcard $(EXT_LUA_DIR)/*.c) ext/stb/sa3_vorbis.c
EXT_C_OBJS   := $(patsubst ext/%.c,$(EXT_BUILDDIR)/%.o,$(EXT_C_SRCS))
EXT_CFLAGS   := -DLUA_USE_C89 -iquote $(EXT_LUA_DIR)

# The Metal renderer (Objective-C only where Metal needs it)
M_SRCS := $(shell find $(C_SUBDIR) -name "*.m")
M_OBJS := $(patsubst $(C_SUBDIR)/%.m,$(C_BUILDDIR)/%.mo,$(M_SRCS))

OBJS     := $(C_OBJS) $(M_OBJS) $(EXT_C_OBJS)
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

VORBIS_CFLAGS := $(shell pkg-config --cflags vorbisenc vorbis ogg 2>/dev/null)
VORBIS_LIBS   := $(shell pkg-config --libs vorbisenc vorbis ogg 2>/dev/null)
ifeq ($(strip $(VORBIS_CFLAGS)),)
  VORBIS_CFLAGS := -I/opt/homebrew/opt/libvorbis/include -I/opt/homebrew/opt/libogg/include
endif
ifeq ($(strip $(VORBIS_LIBS)),)
  VORBIS_LIBS := -L/opt/homebrew/opt/libvorbis/lib -L/opt/homebrew/opt/libogg/lib -lvorbisenc -lvorbis -logg
endif

CPPFLAGS := $(INCLUDE_CPP_ARGS) $(shell sdl2-config --cflags) $(LIBPNG_CFLAGS) $(VORBIS_CFLAGS) $(EXT_CFLAGS) -D DEBUG=$(DEBUG)
# -fwrapv: the game's fixed-point and RNG arithmetic relies on 32-bit two's-complement wraparound
CFLAGS   := $(ARCH_FLAGS) -Wimplicit -Wparentheses -Werror -Wstrict-overflow=1 -Wno-parentheses-equality -Wno-unused-value -fwrapv -x c -S
ifeq ($(DEBUG),1)
  CFLAGS += -g3 -O0
else
  CFLAGS += -O2
endif

LIBS := $(shell sdl2-config --libs) $(LIBPNG_LIBS) $(VORBIS_LIBS) -framework CoreAudio -framework Metal -framework QuartzCore -framework Cocoa -lz -lm

SANITIZE_FLAGS :=
ifneq ($(SANITIZE),0)
  ifeq ($(SANITIZE),asan)
    SANITIZE_FLAGS := -fsanitize=address,undefined -fno-sanitize-recover=address
  else ifeq ($(SANITIZE),tsan)
    SANITIZE_FLAGS := -fsanitize=thread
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

.PHONY: all rom sdl asan ubsan tsan check check-asan check-ubsan check-tsan extract default_mods tools tool_libs clean clean-tools tidy format check_format $(TOOLDIRS)

# Ensure required directories exist
$(shell mkdir -p $(C_BUILDDIR))

# Prints a sub-command's output while the makefile is being parsed
infoshell = $(foreach line, $(shell $1 | sed "s/ /__SPACE__/g"), $(info $(subst __SPACE__, ,$(line))))

# Build the host tools before building the game; skip dependency scanning otherwise
ifeq (,$(filter-out all rom sdl,$(MAKECMDGOALS)))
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

tsan:
	@$(MAKE) SANITIZE=tsan rom

# Every headless check, on the normal build / on the sanitizer build
check:
	@$(MAKE) rom
	@scripts/run_checks.sh ./$(ROM)

check-asan: asan
	@scripts/run_checks.sh ./sa3_asan

check-ubsan: ubsan
	@scripts/run_checks.sh ./sa3_ubsan

check-tsan: tsan
	@scripts/run_checks.sh ./sa3_tsan AUDIOTHREAD

extract: tools
	@$(PYTHON) scripts/extract_assets.py --all --assets-dir $(EXTRACTED_ASSETS_DIR)

tools: $(TOOLDIRS)

tool_libs:
	@$(MAKE) -C tools/_shared CC="$(CC)" CXX="$(CXX)"

$(TOOLDIRS): tool_libs
	@$(MAKE) -C $@ CC="$(CC)" CXX="$(CXX)"

clean: tidy clean-tools

clean-tools:
	@$(foreach tooldir,$(TOOLDIRS),$(MAKE) clean -C $(tooldir);)

tidy:
	@find build -mindepth 1 -maxdepth 1 ! -name 'audio_audit*' -exec $(RM) -r {} + 2>/dev/null || true
	$(RM) -r extracted vanilla
	$(RM) $(BUILD_NAME)*.elf $(BUILD_NAME)*.map $(BUILD_NAME)*.sdl $(BUILD_NAME)

#### RECIPES ####

$(ELF): $(OBJS)
	@echo "$(CC) -Wl,-map,$(MAP) <objects> <lib> -o $@"
	@touch $(ROOT_DIR)/$(MAP)
	@cd $(OBJ_DIR) && $(CC) $(ARCH_FLAGS) $(SANITIZE_FLAGS) -Wl,-map,$(ROOT_DIR)/$(MAP) $(OBJS_REL) $(LIBS) -o $(ROOT_DIR)/$@

default_mods: $(DEFAULT_MOD_ZIPS)

$(DEFAULT_MOD_ZIPS): scripts/build_default_mods.py mods/100_percent_save/mod.json mods/100_percent_save/main.lua mods/all_chao/mod.json mods/all_chao/main.lua
	@echo "PACK $@"
	@$(PYTHON) scripts/build_default_mods.py

$(ROM): $(ELF) $(DEFAULT_MOD_ZIPS)
	rm -f $@
	cp $< $@
	codesign --force --sign - $@

%.png: ;
%.pal: ;

# Harden warnings for platform/shared/ (before $(CFLAGS) so -Wno-parentheses-equality and -Wno-unused-value stay in effect)
$(C_BUILDDIR)/platform/shared/%.o: CFLAGS := -Wall -Wextra -Wno-unused-parameter $(CFLAGS)

# Game sources: cpp -> preproc (charmap strings) -> compile -> assemble
$(C_BUILDDIR)/%.o: $(C_SUBDIR)/%.c
	@echo "$(CC) <flags> -o $@ $<"
	@mkdir -p $(dir $@)
	@$(CPP) $(CPPFLAGS) $< -o $(C_BUILDDIR)/$*.i
	@$(PREPROC) $(C_BUILDDIR)/$*.i sdl "" | $(CC) $(CFLAGS) -o $(C_BUILDDIR)/$*.s -
	@$(AS) $(ARCH_FLAGS) $(C_BUILDDIR)/$*.s -o $@

# Objective-C (the Metal renderer): compiled directly, no preproc pass
$(C_BUILDDIR)/%.mo: $(C_SUBDIR)/%.m
	@echo "$(CC) <objc flags> -o $@ $<"
	@mkdir -p $(dir $@)
	@$(CC) $(ARCH_FLAGS) -x objective-c -fobjc-arc $(CPPFLAGS) $(if $(filter 1,$(DEBUG)),-g3 -O0,-O2) -fwrapv $(SANITIZE_FLAGS) -Wall -Wno-unused-function -c $< -o $@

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
endif

### FORMATTER ###

format:
	@echo $(FORMAT) -i -style=file "**/*.c" "**/*.h"
	@$(FORMAT) -i --verbose -style=file $(FORMAT_SRC_PATHS) $(FORMAT_H_PATHS)

check_format:
	@echo $(FORMAT) -i -style=file --dry-run --Werror "**/*.c" "**/*.h"
	@$(FORMAT) -i --verbose -style=file --dry-run --Werror $(FORMAT_SRC_PATHS) $(FORMAT_H_PATHS)
