# FBNeo PS5: FBNeo's core (src/burn, src/cpu, the libraries it uses), arcade drivers only, as FBNeo's own makefiles
# build it (makefile.burn_rules, makefile.sdl2), for the PS5 or the host. Included by the Makefile.
#
#   $(call core_rules,<out dir>,<C compiler>,<C++ compiler>,<flags>)   -> <out dir>/libfbneo.a
#
# SPDX-License-Identifier: MIT

ROOT := ..
FBNEO_SRC := $(shell python3 tools/fbneo_sources.py $(ROOT) sources)
# zlib (FBNeo's copy): the core's states (and the frontend's zips)
ZLIB_SRC := $(addprefix src/dep/libs/zlib/,adler32.c compress.c crc32.c deflate.c inffast.c inflate.c inftrees.c \
	trees.c uncompr.c zutil.c)
CORE_ALL_SRC := $(FBNEO_SRC) $(ZLIB_SRC)

# (2.7) FBNeo's own include folders too (makefile.burn_rules' alldir): header-only libraries such as dr_libs
FBNEO_DIRS := $(shell python3 tools/fbneo_sources.py $(ROOT) dirs)
CORE_DIRS := $(sort $(dir $(FBNEO_SRC)) $(FBNEO_DIRS)) src/burn/devices src/burn/snd src/cpu src/dep/libs/zlib src/intf/cd \
	src/dep/libs/libchdr/include src/dep/libs/lzma/include src/intf/audio src/burner src/dep/libs/libspng
CORE_INCS = -Icore -I$(GEN_DIR) $(addprefix -I$(ROOT)/,$(CORE_DIRS))
# makefile.sdl2's defines for a little-endian, 64-bit build (no x86 assembly, no 7-Zip, no fastcall)
# (2.7) INCLUDE_FLACMP3_SUPPORT: samples.cpp builds dr_mp3 (and plays FLAC and MP3 samples), which Namco System 10's
# MP3 decoder needs; DR_MP3_NO_STDIO: without its file functions, as libchdr builds dr_flac (the samples come from zips)
# PSX_NO_DRC: the PlayStation CPU (the ZN and Namco System 10 to 12 boards) interpreted: its recompiler wants memory both
# writable and executable, which this port doesn't ask the console for (the MIPS III one is off already: no MIPS3_FBDRC)
CORE_DEFS := -DUSE_SPEEDHACKS -DLSB_FIRST -D__fastcall= -DNO_VIZ -D_LARGEFILE64_SOURCE=0 -D_FILE_OFFSET_BITS=64 \
	-DHAVE_UNISTD_H -DBUILD_PS5 -DCHDR_SYSTEM_ZLIB -DZ7_ST -D_7ZIP_ST -DINCLUDE_FLACMP3_SUPPORT -DDR_MP3_NO_STDIO \
	-DPSX_NO_DRC
CORE_CXXFLAGS := -std=gnu++11 -fno-strict-aliasing -fsigned-char -w -Wno-write-strings
CORE_CFLAGS := -std=gnu99 -fno-strict-aliasing -fsigned-char -w

GEN_DIR := build/generated
GEN_STAMP := $(GEN_DIR)/.stamp
$(GEN_STAMP): tools/gen_headers.sh tools/fbneo_sources.py $(ROOT)/makefile.burn_rules
	sh tools/gen_headers.sh $(ROOT) $(GEN_DIR) $(HOST_CC_GEN) $(HOST_CXX_GEN)
	touch $@
HOST_CC_GEN ?= cc
HOST_CXX_GEN ?= c++

# $(1) out dir, $(2) CC, $(3) CXX, $(4) flags
define core_rules
$(1)/%.o: $(ROOT)/%.cpp | $(GEN_STAMP)
	@mkdir -p $$(dir $$@)
	@$(3) $(4) $(CORE_CXXFLAGS) $(CORE_DEFS) $(CORE_INCS) -c -o $$@ $$<
$(1)/%.o: $(ROOT)/%.c | $(GEN_STAMP)
	@mkdir -p $$(dir $$@)
	@$(2) $(4) $(CORE_CFLAGS) $(CORE_DEFS) $(CORE_INCS) -c -o $$@ $$<
$(1)/m68kops.o: $(GEN_STAMP)
	@$(2) $(4) $(CORE_CFLAGS) $(CORE_DEFS) $(CORE_INCS) -c -o $$@ $(GEN_DIR)/m68kops.c
$(1)/libfbneo.a: $(patsubst %.c,$(1)/%.o,$(patsubst %.cpp,$(1)/%.o,$(CORE_ALL_SRC))) $(1)/m68kops.o
	@rm -f $$@
	@echo "  AR $$@ ($$(words $$^) objects)"
	@$(AR) rcs $$@ $$^
# (the core has no header dependencies: a header change needs a clean core build; 2.7: the port's own Model 2, which
# had its own, is upstream's now)
$(1)/src/burn/burn_hdd.o: $(ROOT)/src/burn/burn_hdd.h
# (2.7, fbneo-ps5#11) FBNeo's cheat file loader, with the burner headers of its headless frontend (BUILD_HEADLESS: no GUI
# behind them); what it takes from a frontend is in core/burn_frontend.cpp
$(1)/src/burner/conc.o: $(ROOT)/src/burner/conc.cpp | $(GEN_STAMP)
	@mkdir -p $$(dir $$@)
	@$(3) $(4) $(CORE_CXXFLAGS) $(CORE_DEFS) -DBUILD_HEADLESS $(CORE_INCS) -I$(ROOT)/src/burner/headless -I$(ROOT)/src/intf \
		-I$(ROOT)/src/intf/input -I$(ROOT)/src/intf/video -c -o $$@ $$<
# (2.7: the port changes FinalBurn Neo's thready.h, its threads on the PS5: the files that use it are made again with it)
$(patsubst $(ROOT)/%.cpp,$(1)/%.o,$(THREADY_USERS)): $(ROOT)/src/burn/devices/thready.h
endef
THREADY_USERS := $(shell grep -rl --include=*.cpp 'thready\.h' $(ROOT)/src/burn $(ROOT)/src/cpu)
# (the generated headers are order-only for the core's objects: burn.o holds the driver list, rebuilt with it)
$(HOST_CORE_OUT)/src/burn/burn.o $(PS5_CORE_OUT)/src/burn/burn.o: $(GEN_STAMP)
