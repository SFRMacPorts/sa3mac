#
# NOTE: Overrideable default flags are set in config.mk
#
include config.mk

MAKEFLAGS += --no-print-directory

# Clear the default suffixes
.SUFFIXES:
# Don't delete intermediate files
.SECONDARY:
# Delete files that weren't built properly
.DELETE_ON_ERROR:
# Secondary expansion is required for dependency variables in object rules.
.SECONDEXPANSION:

# Quotes must remain to ensure that paths with spaces are respected
ROOT_DIR := "$(shell dirname "$(realpath $(firstword $(MAKEFILE_LIST)))")"
HOST_OS  := $(shell uname -s 2>/dev/null || echo Windows_NT)
ifeq ($(OS),Windows_NT)
  EXE := .exe
else ifneq (,$(findstring MINGW,$(HOST_OS))$(findstring MSYS,$(HOST_OS))$(findstring CYGWIN,$(HOST_OS)))
  EXE := .exe
else
  EXE :=
endif
OS := $(HOST_OS)

PYTHON := $(shell command -v python3 2>/dev/null || command -v python 2>/dev/null)
ifeq (,$(PYTHON))
  PYTHON := python3
endif

ifeq ($(HOST_OS),Darwin)
  HOST_CC  ?= cc
  HOST_CXX ?= c++
else
  HOST_CC  ?= gcc
  HOST_CXX ?= g++
endif

### TOOLCHAIN ###

# GBA
ifeq ($(PLATFORM),gba)
  TOOLCHAIN := $(DEVKITARM)
  COMPARE ?= 0

  ifeq (compare,$(MAKECMDGOALS))
    COMPARE := 1
  endif

  # don't use dkP's base_tools anymore
  # because the redefinition of $(CC) conflicts
  # with when we want to use $(CC) to preprocess files
  # thus, manually create the variables for the bin
  # files, or use arm-none-eabi binaries on the system
  # if dkP is not installed on this system

  ifneq (,$(TOOLCHAIN))
    ifneq ($(wildcard $(TOOLCHAIN)/bin),)
	  export PATH := $(TOOLCHAIN)/bin:$(PATH)
    endif
  endif

  PREFIX := arm-none-eabi-
# x86
else ifeq ($(CPU_ARCH),i386)
  ifeq ($(PLATFORM),sdl_win32)
    TOOLCHAIN := /usr/x86_64-w64-mingw32/
    PREFIX := x86_64-w64-mingw32-
  else ifeq ($(PLATFORM),win32)
    TOOLCHAIN := /usr/x86_64-w64-mingw32/
    PREFIX := x86_64-w64-mingw32-
  endif
else
# Native
  ifneq ($(PLATFORM),sdl)
    $(error Unsupported CPU arch for platform '$(CPU_ARCH)', '$(PLATFORM)')
  endif
endif # (PLATFORM == gba)


# Note: EXE is detected above alongside HOST_OS.

SHELL     := /bin/bash -o pipefail
SHA1 	  := $(shell { command -v sha1sum || command -v shasum; } 2>/dev/null) -c

ifeq ($(PLATFORM),gba)
CC1       := tools/agbcc/bin/agbcc$(EXE)
CC1_OLD   := tools/agbcc/bin/old_agbcc$(EXE)
else ifeq ($(PLATFORM),sdl)
  ifeq ($(HOST_OS),Darwin)
    CC1       := $(HOST_CC)
    CC1_OLD   := $(CC1)
  else
    CC1       := $(PREFIX)gcc$(EXE)
    CC1_OLD   := $(CC1)
  endif
else
CC1       := $(PREFIX)gcc$(EXE)
CC1_OLD   := $(CC1)
endif

ifeq ($(PLATFORM),sdl)
  ifeq ($(HOST_OS),Darwin)
    CPP       := $(HOST_CC) -E
    AS        := $(HOST_CC) -c
  else
    CPP       := $(PREFIX)cpp
    AS        := $(PREFIX)as
  endif
else
  CPP       := $(PREFIX)cpp
  AS        := $(PREFIX)as
endif

LD        := $(PREFIX)ld
OBJCOPY   := $(PREFIX)objcopy

FORMAT    := clang-format-13

### TOOLS ###
GFX 	  := tools/gbagfx/gbagfx$(EXE)
ENT_POS   := tools/entity_positions/entity_positions$(EXE)
AIF		  := tools/aif2pcm/aif2pcm$(EXE)
BIN2C     := tools/bin2c/bin2c$(EXE)
MID2AGB   := tools/mid2agb/mid2agb$(EXE)
SCANINC   := tools/scaninc/scaninc$(EXE)
PREPROC	  := tools/preproc/preproc$(EXE)
RAMSCRGEN := tools/ramscrgen/ramscrgen$(EXE)
FIX 	  := tools/gbafix/gbafix$(EXE)

TOOLDIRS := $(filter-out tools/agbcc/ tools/BriBaSA_ex/, $(dir $(wildcard tools/*/Makefile)))
TOOLBASE = $(TOOLDIRS:tools/%=%)
TOOLS = $(foreach tool,$(TOOLBASE),tools/$(tool)/$(tool)$(EXE))

### DEPS ###

SDL_MINGW_PKG     := $(ROOT_DIR)/ext/SDL2-2.30.3/x86_64-w64-mingw32
SDL_MINGW_INCLUDE := $(SDL_MINGW_PKG)/include/SDL2
SDL_MINGW_SDL_DLL := $(SDL_MINGW_PKG)/bin/SDL2.dll
SDL_MINGW_LIB     := $(SDL_MINGW_PKG)/lib
SDL_MINGW_FLAGS   := -I$(SDL_MINGW_INCLUDE) -D_THREAD_SAFE
SDL_MINGW_LIBS    := -L$(SDL_MINGW_LIB) -lSDL2main -lSDL2.dll

LIBABGSYSCALL_LIBS := -L$(ROOT_DIR)/libagbsyscall -lagbsyscall

### FILES ###

OBJ_DIR  := build/$(PLATFORM)/$(BUILD_NAME)
ifeq ($(PLATFORM),gba)
ROM      := $(BUILD_NAME).gba
ELF      := $(ROM:.gba=.elf)
MAP      := $(ROM:.gba=.map)
else ifeq ($(PLATFORM),sdl)
ROM      := $(BUILD_NAME).sdl
ELF      := $(ROM).elf
MAP      := $(ROM).map
else
ROM      := $(BUILD_NAME).$(PLATFORM).exe
ELF      := $(ROM:.exe=.elf)
MAP      := $(ROM:.exe=.map)
endif

INCLUDE_DIRS = include extracted/data
INCLUDE_CPP_ARGS := $(INCLUDE_DIRS:%=-iquote %)
INCLUDE_SCANINC_ARGS := $(INCLUDE_DIRS:%=-I %)

ASM_SUBDIR = asm
ASM_BUILDDIR = $(OBJ_DIR)/$(ASM_SUBDIR)

C_SUBDIR = src
C_BUILDDIR = $(OBJ_DIR)/$(C_SUBDIR)

DATA_ASM_SUBDIR = data
DATA_ASM_BUILDDIR = $(OBJ_DIR)/$(DATA_ASM_SUBDIR)

ifeq ($(PLATFORM),gba)
C_SRCS := $(shell find $(C_SUBDIR) -name "*.c" -not -path "*/platform/*")
else ifeq ($(PLATFORM),sdl)
C_SRCS := $(shell find $(C_SUBDIR) -name "*.c" -not -path "*/platform/win32/*")
else ifeq ($(PLATFORM),sdl_win32)
C_SRCS := $(shell find $(C_SUBDIR) -name "*.c" -not -path "*/platform/win32/*")
else ifeq ($(PLATFORM),win32)
C_SRCS := $(shell find $(C_SUBDIR) -name "*.c" -not -path "*/platform/pret_sdl/*")
else
C_SRCS := $(shell find $(C_SUBDIR) -name "*.c")
endif
C_OBJS := $(patsubst $(C_SUBDIR)/%.c,$(C_BUILDDIR)/%.o,$(C_SRCS))

# Platform not included as we only need the headers for decomp scratches
C_HEADERS := $(shell find include -name "*.h" -not -path "*/platform/*")

ifeq ($(PLATFORM),gba)
C_ASM_SRCS := $(shell find $(C_SUBDIR) -name "*.s")
C_ASM_OBJS := $(patsubst $(C_SUBDIR)/%.s,$(C_BUILDDIR)/%.o,$(C_ASM_SRCS))

ASM_SRCS := $(wildcard $(ASM_SUBDIR)/*.s)
ASM_OBJS := $(patsubst $(ASM_SUBDIR)/%.s,$(ASM_BUILDDIR)/%.o,$(ASM_SRCS))

DATA_ASM_SRCS := $(wildcard $(DATA_ASM_SUBDIR)/*.s)
DATA_ASM_OBJS := $(patsubst $(DATA_ASM_SUBDIR)/%.s,$(DATA_ASM_BUILDDIR)/%.o,$(DATA_ASM_SRCS))
endif

EXTRACTED_SUBDIR = extracted/data
EXTRACTED_ASSETS_DIR = extracted/assets
EXTRACTED_BUILDDIR = $(OBJ_DIR)/$(EXTRACTED_SUBDIR)
EXTRACTED_DATA_NAMES := $(shell $(PYTHON) scripts/extract_assets.py --list)
EXTRACTED_C_SRCS := $(addprefix $(EXTRACTED_SUBDIR)/,$(addsuffix .c,$(EXTRACTED_DATA_NAMES)))
EXTRACTED_C_OBJS := $(patsubst $(EXTRACTED_SUBDIR)/%.c,$(EXTRACTED_BUILDDIR)/%.o,$(EXTRACTED_C_SRCS))
EXTRACTOR_SCRIPTS := scripts/extract_assets.py $(wildcard scripts/extractors/*.py)

ifeq ($(PLATFORM),sdl)
UI_ASSETS_H := $(EXTRACTED_SUBDIR)/sa3_ui_assets.h
UI_ASSETS_C := $(EXTRACTED_SUBDIR)/sa3_ui_assets.c
UI_ASSETS_OBJ := $(EXTRACTED_BUILDDIR)/sa3_ui_assets.o
else
UI_ASSETS_H :=
UI_ASSETS_C :=
UI_ASSETS_OBJ :=
endif

OBJS := $(C_OBJS) $(ASM_OBJS) $(C_ASM_OBJS) $(DATA_ASM_OBJS) $(EXTRACTED_C_OBJS) $(UI_ASSETS_OBJ)
OBJS_REL := $(patsubst $(OBJ_DIR)/%,%,$(OBJS))

FORMAT_SRC_PATHS := $(shell find . -name "*.c" ! -path '*/src/data/*' ! -path '*/build/*' ! -path '*/ext/*' ! -path '*/extracted/*')
FORMAT_H_PATHS   := $(shell find . -name "*.h" ! -path '*/build/*' ! -path '*/ext/*' ! -path '*/extracted/*')

### COMPILER FLAGS ###

# -P disables line markers (don't EVER use this, if you want proper debug info!)
# -I sets an include path
# -D defines a symbol
CPPFLAGS ?= $(INCLUDE_CPP_ARGS) -D $(GAME_REGION)
CC1FLAGS ?= -Wimplicit -Wparentheses -Werror

ifneq ($(GAME_VARIANT), DEFAULT)
	CPPFLAGS += -D $(GAME_VARIANT)
endif

# These have to(?) be defined this way, because
# the C-preprocessor cannot resolve stuff like:
# #if (PLATFORM == gba), where PLATFORM is defined via -D.
ifeq ($(PLATFORM),gba)
	INCLUDE_SCANINC_ARGS += -I tools/agbcc/include
	CPPFLAGS += -D PLATFORM_GBA=1 -D PLATFORM_SDL=0 -D PLATFORM_WIN32=0 -D CPU_ARCH_X86=0 -D CPU_ARCH_ARM=1 -nostdinc -I tools/agbcc/include
	CC1FLAGS += -fhex-asm -fshort-enums

ifeq ($(BUILD_NAME), sa1)
    # It seems this bug was introduced to GCC after SA1 released.
    PROLOGUE_FIX := -fprologue-bugfix
endif # BUILD_NAME == sa1

else
	CC1FLAGS += -Wstrict-overflow=1
	ifeq ($(PLATFORM),sdl)
		LIBPNG_CFLAGS := $(shell pkg-config --cflags libpng 2>/dev/null)
		LIBPNG_LIBS   := $(shell pkg-config --libs libpng 2>/dev/null)
		ifeq ($(HOST_OS),Darwin)
			ifeq ($(strip $(LIBPNG_CFLAGS)),)
				LIBPNG_CFLAGS := -I/opt/homebrew/opt/libpng/include
			endif
			ifeq ($(strip $(LIBPNG_LIBS)),)
				LIBPNG_LIBS := -L/opt/homebrew/opt/libpng/lib -lpng16
			endif
		endif
		CC1FLAGS += -Wno-parentheses-equality -Wno-unused-value
		CPPFLAGS += -D TITLE_BAR=$(BUILD_NAME).$(PLATFORM) -D PLATFORM_GBA=0 -D PLATFORM_SDL=1 -D PLATFORM_WIN32=0 $(shell sdl2-config --cflags) $(LIBPNG_CFLAGS)
	else ifeq ($(PLATFORM),sdl_win32)
		CPPFLAGS += -D TITLE_BAR=$(BUILD_NAME).$(PLATFORM) -D PLATFORM_GBA=0 -D PLATFORM_SDL=1 -D PLATFORM_WIN32=0 $(SDL_MINGW_FLAGS)
	else ifeq ($(PLATFORM),win32)
		CPPFLAGS += -D TITLE_BAR=$(BUILD_NAME).$(PLATFORM) -D PLATFORM_GBA=0 -D PLATFORM_SDL=0 -D PLATFORM_WIN32=1
	endif

	ifeq ($(CPU_ARCH),i386)
        CPPFLAGS += -D CPU_ARCH_X86=1 -D CPU_ARCH_ARM=0

        # Use the more legible Intel dialect for x86, without underscores
        CC1FLAGS += -masm=intel
	else 
        CPPFLAGS += -D CPU_ARCH_X86=0 -D CPU_ARCH_ARM=0
	endif
endif

ifeq ($(PLATFORM),gba)
  ASFLAGS  += -mcpu=arm7tdmi -mthumb-interwork
  CC1FLAGS += -mthumb-interwork
else
  ifeq ($(PLATFORM), sdl)
    # for modern we are using a modern compiler
    # so instead of CPP we can use gcc -E to "preprocess only"
    CPP := $(CC1) -E
  endif
  # Allow file input through stdin on modern GCC and set it to "compile only"
  CC1FLAGS += -x c -S
endif

ifeq ($(DEBUG),1)
  CC1FLAGS += -g3 -O0
  CPPFLAGS += -D DEBUG=1
else
  CC1FLAGS += -O2
  CPPFLAGS += -D DEBUG=0
endif

ifeq ($(PORTABLE),1)
  CPPFLAGS += -D PORTABLE=1
else
  CPPFLAGS += -D PORTABLE=0
endif

ifeq ($(TAS_TESTING),1)
  CPPFLAGS += -D TAS_TESTING=1
else
  CPPFLAGS += -D TAS_TESTING=0
endif

ifeq ($(NON_MATCHING),1)
# TODO: We use "#if(n)def NON_MATCHING a lot, maybe we should switch to "#if (!)NON_MATCHING"
  CPPFLAGS += -D NON_MATCHING=1
endif

ifeq ($(ENABLE_DECOMP_CREDITS),0)
  CPPFLAGS += -D ENABLE_DECOMP_CREDITS=0
else
  CPPFLAGS += -D ENABLE_DECOMP_CREDITS=1
endif

### LINKER FLAGS ###

# GBA
ifeq ($(PLATFORM),gba)
    MAP_FLAG := -Map
# Native
else ifeq ($(PLATFORM),sdl)
    ifeq ($(OS), Darwin)
        MAP_FLAG := -Wl,-map,
    else
        MAP_FLAG := -Xlinker -Map=
    endif
# Win32
else
    MAP_FLAG := -Xlinker -Map=
endif

# Libs
ifeq ($(PLATFORM),gba)
    LIBS := $(ROOT_DIR)/tools/agbcc/lib/libgcc.a $(ROOT_DIR)/tools/agbcc/lib/libc.a $(LIBABGSYSCALL_LIBS)
else ifeq ($(PLATFORM),sdl)
    ifeq ($(OS), Darwin)
        LIBS := $(shell sdl2-config --cflags --libs) $(LIBPNG_LIBS) -lz -lm -Wl,-export_dynamic
    else
        LIBS := $(shell sdl2-config --cflags --libs) $(LIBPNG_LIBS) -lz -lm -rdynamic -ldl
    endif
else ifeq ($(PLATFORM),sdl_win32)
    LIBS := -mwin32 -lkernel32 -lwinmm -lmingw32 -lxinput $(SDL_MINGW_LIBS)
else ifeq ($(PLATFORM), win32)
    LIBS := -mwin32 -lkernel32 -lwinmm -lgdi32 -lxinput -lopengl32 $(LIBABGSYSCALL_LIBS)
endif

#### MAIN TARGETS ####

# these commands will run regardless of deps being completed
.PHONY: clean tools tidy clean-tools extract $(TOOLDIRS) libagbsyscall

# Ensure required directories exist
$(shell mkdir -p $(C_BUILDDIR) $(ASM_BUILDDIR) $(DATA_ASM_BUILDDIR) $(EXTRACTED_BUILDDIR))

# a special command which ensures that stdout and stderr
# get printed instead of output into the makefile
infoshell = $(foreach line, $(shell $1 | sed "s/ /__SPACE__/g"), $(info $(subst __SPACE__, ,$(line))))

# Build tools when building the rom
# Disable dependency scanning for clean/tidy/tools
ifeq (,$(filter-out all rom compare libagbsyscall,$(MAKECMDGOALS)))
ifeq (,$(wildcard baserom_sa3.gba))
  $(error Missing baserom_sa3.gba in $(CURDIR). Please supply a legally obtained Sonic Advance 3 (Europe) ROM matching sa3.sha1 as baserom_sa3.gba)
endif
# if we are doing any of these things, build tools first
$(call infoshell, $(MAKE) tools)
# ensure that tools did build
MAKE_TOOLS_OUTCOME=$(shell $(MAKE) tools > /dev/null 2>&1 && echo 0 || echo 1)
ifneq ($(MAKE_TOOLS_OUTCOME),0)
  $(error Make tools command failed!)
endif
else
NODEP ?= 1
endif

# When not building tools, we should specify this
ifneq ($(NODEP),1)
ifeq ($(HOST_OS),Darwin)
# MacOS refuses to link the songs data because some pointers
# are not aligned. The music player code reads pointers from raw
# bytes, so they don't need to be aligned. But this is a simple
# work around which tells the compiler not to care. Once we are
# compiling the songs to C, we can cast the pointers to integers
# which means the linker will not notice.
#
# TODO: compile songs to C so that we can work around this.
export MACOSX_DEPLOYMENT_TARGET := 11
endif
endif

ifeq ($(PLATFORM),gba)
# Use the old compiler for m4a, as it was prebuilt and statically linked to the original codebase
# PROLOGUE_FIX has to be set to nothing, since -fprologue-bugfix does not work with oldagbcc
$(C_BUILDDIR)/lib/m4a/m4a.o: CC1 := $(CC1_OLD)
$(C_BUILDDIR)/lib/m4a/m4a.o: PROLOGUE_FIX :=
# Use `-O1` for agb_flash libs, as these were also prebuilt
$(C_BUILDDIR)/lib/agb_flash/agb_flash.o:  CC1FLAGS := -O1 -mthumb-interwork -Werror
$(C_BUILDDIR)/lib/agb_flash/agb_flash%.o: CC1FLAGS := -O1 -mthumb-interwork -Werror
endif

#### Main Targets ####

ifeq ($(PLATFORM),gba)
all: compare

compare: rom
	$(SHA1) $(BUILD_NAME).sha1
else
all: rom
endif

rom: $(ROM)

extract: tools
	@$(PYTHON) scripts/extract_assets.py --all --out-dir $(EXTRACTED_SUBDIR) --assets-dir $(EXTRACTED_ASSETS_DIR)

tools: $(TOOLDIRS)

tool_libs:
	@$(MAKE) -C tools/_shared CC="$(HOST_CC)" CXX="$(HOST_CXX)"

clean: tidy clean-tools
#	@$(MAKE) clean -C tools/BriBaSA_ex
#	@$(MAKE) clean -C chao_garden
#	@$(MAKE) clean -C multi_boot/subgame_bootstrap
#	@$(MAKE) clean -C multi_boot/programs/subgame_loader
#	@$(MAKE) clean -C multi_boot/collect_rings
	@$(MAKE) clean -C libagbsyscall PLATFORM=$(PLATFORM) CPU_ARCH=$(CPU_ARCH)

	find . \( -iwholename './data/maps/*/*/entities/*.bin' -o -iname '*.1bpp' -o -iname '*.4bpp' -o -iname '*.8bpp' -o -iname '*.gbapal' -o -iname '*.lz' -o -iname '*.rl' -o -iname '*.latfont' -o -iname '*.hwjpnfont' -o -iname '*.fwjpnfont' \) -exec $(RM) {} +

clean-tools:
	@$(foreach tooldir,$(TOOLDIRS),$(MAKE) clean -C $(tooldir);)

tidy:
	$(RM) -r build/* extracted
	#$(RM) SDL2.dll
	$(RM) $(BUILD_NAME)*.exe $(BUILD_NAME)*.elf $(BUILD_NAME)*.map $(BUILD_NAME)*.sdl $(BUILD_NAME)*.gba

japan: ; @$(MAKE) GAME_REGION=JAPAN

europe: ; @$(MAKE) GAME_REGION=EUROPE

sdl: ; @$(MAKE) PLATFORM=sdl

sdl_win32:
	@$(MAKE) PLATFORM=sdl_win32 CPU_ARCH=i386

win32: ; @$(MAKE) PLATFORM=win32 CPU_ARCH=i386

#### RECIPES ####

$(EXTRACTED_ASSETS_DIR)/%.s: $(EXTRACTED_ASSETS_DIR)/%.mid ; $(MID2AGB) $< $@

%.s: ;
%.png: ;
%.pal: ;
%.aif: ;
%.mid: ;

%.1bpp: %.png  ; $(GFX) $< $@
%.4bpp: %.png  ; $(GFX) $< $@
%.8bpp: %.png  ; $(GFX) $< $@
%.gbapal: %.pal ; $(GFX) $< $@
%.gbapal: %.png ; $(GFX) $< $@
%.4bpp.lz: %.4bpp ; $(GFX) $< $@
%.8bpp.lz: %.8bpp ; $(GFX) $< $@
%.4bpp.rl: %.4bpp ; $(GFX) $< $@
%.8bpp.rl: %.8bpp ; $(GFX) $< $@
%.bin.rl: %.bin ; $(GFX) $< $@
%.pcm.bin: %.aif ; $(AIF) $< $@

chao_garden/mb_chao_garden.gba.lz: chao_garden/mb_chao_garden.gba 
	$(GFX) $< $@ -search 1
    
data/mb_chao_garden_japan.gba.lz: data/mb_chao_garden_japan.gba
	$(GFX) $< $@ -search 1

%interactables.bin: %interactables.csv
	$(ENT_POS) $< $@ -entities INTERACTABLES -header "./include/constants/interactables.h"

%itemboxes.bin: %itemboxes.csv
	$(ENT_POS) $< $@ -entities ITEMS -header "./include/constants/items.h"

%enemies.bin: %enemies.csv
	$(ENT_POS) $< $@ -entities ENEMIES -header "./include/constants/enemies.h"

%rings.bin: %rings.csv
	$(ENT_POS) $< $@ -entities RINGS

%.gba.lz: %.gba 
	$(GFX) $< $@
%.bin.lz: %.bin 
	$(GFX) $< $@

%.lz: % ; $(GFX) $< $@
%.rl: % ; $(GFX) $< $@

%.bin: %.aif ; $(AIF) $< $@

ifeq ($(PLATFORM),gba)
ELF_DEPS := $(OBJS) libagbsyscall
else ifeq ($(PLATFORM),win32)
ELF_DEPS := $(OBJS) libagbsyscall
else
ELF_DEPS := $(OBJS)
endif

$(ELF): $(ELF_DEPS)
ifeq ($(PLATFORM),gba)
	@echo "$(LD) -T $(LDSCRIPT) $(MAP_FLAG) $(MAP) <objects> <lib> -o $@"
	@$(CPP) -P $(CPPFLAGS) $(LDSCRIPT) > $(OBJ_DIR)/$(LDSCRIPT)
	@cd $(OBJ_DIR) && $(LD) -T $(LDSCRIPT) $(MAP_FLAG) $(ROOT_DIR)/$(MAP) $(OBJS_REL) $(LIBS) -o $(ROOT_DIR)/$@
else
	@echo "$(CC1) $(MAP_FLAG)$(MAP) <objects> <lib> -o $@"
	@touch $(ROOT_DIR)/$(MAP)
	@cd $(OBJ_DIR) && $(CC1) $(MAP_FLAG)$(ROOT_DIR)/$(MAP) $(OBJS_REL) $(LIBS) -o $(ROOT_DIR)/$@
endif

ifeq ($(PLATFORM),sdl)
DEFAULT_MOD_ZIPS := mods/100_percent_save.zip mods/all_chao.zip

.PHONY: default_mods
default_mods: $(DEFAULT_MOD_ZIPS)

$(DEFAULT_MOD_ZIPS): scripts/build_default_mods.py mods/100_percent_save/mod.json mods/100_percent_save/patches.json mods/all_chao/mod.json mods/all_chao/patches.json
	@echo "PACK $@"
	@$(PYTHON) scripts/build_default_mods.py
endif

$(ROM): $(ELF) $(DEFAULT_MOD_ZIPS)
ifeq ($(PLATFORM),gba)
	$(OBJCOPY) -O binary --gap-fill 0xff --pad-to 0x9000000 $< $@
	$(FIX) $@ -p -t"$(TITLE)" -c$(GAME_CODE) -m$(MAKER_CODE) -r$(GAME_REVISION) --silent
else ifeq ($(PLATFORM),sdl)
	rm -f $@
	cp $< $@
ifeq ($(HOST_OS),Darwin)
	codesign --force --sign - $@
endif
else
	$(OBJCOPY) -O pei-x86-64 $< $@
endif

ifneq ($(UI_ASSETS_H),)
$(UI_ASSETS_H) $(UI_ASSETS_C): scripts/build_ui_assets.py $(EXTRACTED_SUBDIR)/gfx_data_1.c $(EXTRACTED_SUBDIR)/data_1_3.c $(EXTRACTED_SUBDIR)/tilemap_data_2.c src/data/sa3/animations/animations.c
	@echo "UI_ASSETS $@"
	@$(PYTHON) scripts/build_ui_assets.py --out-dir $(EXTRACTED_SUBDIR)

$(C_BUILDDIR)/platform/shared/overlay_menu.o $(C_BUILDDIR)/platform/shared/overlay_menu.d: $(UI_ASSETS_H)
endif

$(EXTRACTED_SUBDIR)/%.c: baserom_sa3.gba $(EXTRACTOR_SCRIPTS)
	@echo "EXTRACT $@"
	@$(PYTHON) scripts/extract_assets.py --target $* --out-dir $(EXTRACTED_SUBDIR) --assets-dir $(EXTRACTED_ASSETS_DIR)
	@touch $@

$(EXTRACTED_BUILDDIR)/%.o: $(EXTRACTED_SUBDIR)/%.c
	@echo "$(CC1) <flags> -o $@ $<"
	@$(shell mkdir -p $(shell dirname '$(EXTRACTED_BUILDDIR)/$*.i'))
	@$(CPP) $(CPPFLAGS) $< -o $(EXTRACTED_BUILDDIR)/$*.i
	@$(PREPROC) $(EXTRACTED_BUILDDIR)/$*.i $(PLATFORM) "" | $(CC1) $(PROLOGUE_FIX) $(CC1FLAGS) -o $(EXTRACTED_BUILDDIR)/$*.s -
ifeq ($(PLATFORM), gba)
	@printf ".text\n\t.align\t2, 0\n" >> $(EXTRACTED_BUILDDIR)/$*.s
endif
	@$(AS) $(ASFLAGS) $(EXTRACTED_BUILDDIR)/$*.s -o $@

$(EXTRACTED_BUILDDIR)/%.d: $(EXTRACTED_SUBDIR)/%.c
	@$(shell mkdir -p $(shell dirname '$(EXTRACTED_BUILDDIR)/$*.d'))
	$(SCANINC) -M $@ $(INCLUDE_SCANINC_ARGS) $<

# Build c sources, and ensure alignment
$(C_BUILDDIR)/%.o: $(C_SUBDIR)/%.c
	@echo "$(CC1) <flags> -o $@ $<"
	@$(shell mkdir -p $(shell dirname '$(C_BUILDDIR)/$*.i'))
	@$(CPP) $(CPPFLAGS) $< -o $(C_BUILDDIR)/$*.i
	@$(PREPROC) $(C_BUILDDIR)/$*.i $(PLATFORM) "" | $(CC1) $(PROLOGUE_FIX) $(CC1FLAGS) -o $(C_BUILDDIR)/$*.s -
ifeq ($(PLATFORM), gba)
	@printf ".text\n\t.align\t2, 0\n" >> $(C_BUILDDIR)/$*.s
endif
	@$(AS) $(ASFLAGS) $(C_BUILDDIR)/$*.s -o $@

# Scan the src dependencies to determine if any dependent files have changed
$(C_BUILDDIR)/%.d: $(C_SUBDIR)/%.c
	@$(shell mkdir -p $(shell dirname '$(C_BUILDDIR)/$*.d'))
	$(SCANINC) -M $@ $(INCLUDE_SCANINC_ARGS) $<

# rule for sources from the src dir (parts of libraries)
$(C_BUILDDIR)/%.o: $(C_SUBDIR)/%.s
	@echo "$(AS) <flags> -o $@ $<"
	@$(AS) $(ASFLAGS) -o $@ $<

$(ASM_BUILDDIR)/%.o: $(ASM_SUBDIR)/%.s $$(asm_dep)
	@echo "$(AS) <flags> -o $@ $<"
	@$(AS) $(ASFLAGS) -o $@ $<

$(DATA_ASM_BUILDDIR)/%.o: $(DATA_ASM_SUBDIR)/%.s
	@echo "$(AS) <flags> -o $@ $<"
	@$(PREPROC) $< $(PLATFORM) "" | $(CPP) $(CPPFLAGS) - | $(AS) $(ASFLAGS) -o $@ -

# Scan the ASM data dependencies to determine if any .inc files have changed
$(DATA_ASM_BUILDDIR)/%.d: $(DATA_ASM_SUBDIR)/%.s
	$(SCANINC) -M $@ $(INCLUDE_SCANINC_ARGS) $<
    
ifneq ($(NODEP),1)
-include $(addprefix $(OBJ_DIR)/,$(C_SRCS:.c=.d))
ifeq ($(PLATFORM),gba)
-include $(addprefix $(OBJ_DIR)/,$(DATA_ASM_SRCS:.s=.d))
endif
-include $(addprefix $(OBJ_DIR)/,$(EXTRACTED_C_SRCS:.c=.d))
endif

### SUB-PROGRAMS ###

chao_garden/mb_chao_garden.gba: 
ifeq ($(PLATFORM), gba)
	@$(MAKE) -C chao_garden DEBUG=0
else
	@echo "Not building on the chao garden rom, as platform is $(PLATFORM)"
	@printf "1" > chao_garden/mb_chao_garden.gba
endif

chao_garden: tools
	@$(MAKE) -C chao_garden DEBUG=0
    
# Dependency here is already explicit, but we sometimes get a race condition if this
# is not specified
multi_boot/subgame_bootstrap/subgame_bootstrap.gba: multi_boot/programs/subgame_loader/subgame_loader.bin
ifeq ($(PLATFORM), gba)
	@$(MAKE) -C multi_boot/subgame_bootstrap DEBUG=0
else
	@echo "Not building on the subgame bootstrap rom, as platform is $(PLATFORM)" 
	@printf "1" > multi_boot/subgame_bootstrap/subgame_bootstrap.gba
endif

multi_boot/programs/subgame_loader/subgame_loader.bin:
ifeq ($(PLATFORM), gba)
	@$(MAKE) -C multi_boot/programs/subgame_loader DEBUG=0
else
	@echo "Not building on the subgame loader rom, as platform is $(PLATFORM)" 
	@printf "1" > multi_boot/programs/subgame_loader/subgame_loader.bin
endif

multi_boot/collect_rings/mb_signed_collect_rings.gba:
ifeq ($(PLATFORM), gba)
	@$(MAKE) -C multi_boot/collect_rings DEBUG=0
else
	@echo "Not building on the collect the rings rom, as platform is $(PLATFORM)" 
	@printf "1" > multi_boot/collect_rings/mb_signed_collect_rings.gba
endif

subgame_bootstrap: tools
	@$(MAKE) -C multi_boot/subgame_bootstrap DEBUG=0

subgame_loader: tools
	@$(MAKE) -C multi_boot/programs/subgame_loader DEBUG=0

collect_rings: tools
	@$(MAKE) -C multi_boot/collect_rings DEBUG=0

libagbsyscall:
	@$(MAKE) -C libagbsyscall MODERN=0 PLATFORM=$(PLATFORM) CPU_ARCH=$(CPU_ARCH)

#bribasa:
#	@$(MAKE) -C tools/BriBaSA_ex

$(TOOLDIRS): tool_libs
	@$(MAKE) -C $@ CC="$(HOST_CC)" CXX="$(HOST_CXX)"
    
### DEPS INSTALL COMMANDS ###

$(SDL_MINGW_LIB):
	@mkdir -p ext
	cd ext && wget -qO- https://github.com/libsdl-org/SDL/releases/download/release-2.30.3/SDL2-devel-2.30.3-mingw.zip | bsdtar -xvf-

SDL2.dll: $(SDL_MINGW_LIB)
	cp $(SDL_MINGW_SDL_DLL) SDL2.dll

### FORMATTER ###

format:
	@echo $(FORMAT) -i -style=file "**/*.c" "**/*.h"
	@$(FORMAT) -i --verbose -style=file $(FORMAT_SRC_PATHS) $(FORMAT_H_PATHS)

check_format:
	@echo $(FORMAT) -i -style=file --dry-run --Werror "**/*.c" "**/*.h"
	@$(FORMAT) -i --verbose -style=file --dry-run --Werror $(FORMAT_SRC_PATHS) $(FORMAT_H_PATHS)


### DECOMP TOOLS ###

CONTEXT_FLAGS := -DNULL="(void*)0"  -DM2C -DPLATFORM_GBA=1 -DGEN_CTX=1 -Dsize_t=int -D "offsetof(TYPE, MEMBER)"="((size_t)&((TYPE *)0)->MEMBER)"

ctx.c: $(C_HEADERS)
	cat tools/agbcc/include/stdint.h > ctx.h # Create stdint.h to ctx.h with '>'
	@for header in $(C_HEADERS); do echo "#include \"$$header\""; done >> ctx.h # append other headers to ctx.h using '>>'
	gcc -P -E -dD -undef -I ./tools/agbcc/include -I include $(CONTEXT_FLAGS) ctx.h | sed '/^\/\/ TODO: Remove M2C occurences EVERYWHERE once ctx is not needed anymore!/d' | sed '/#undef/d' | sed '/typedef unsigned long int int;/d' | sed 's/__attribute__((.*))//' | sed '/^#define __STDC/d' > ctx.c
	rm ctx.h
