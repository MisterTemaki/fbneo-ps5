# FBNeo PS5
#   make ps5    -> build/ps5/FBNeoPS5.elf   the payload to send with the PS5 Payload Manager / ELF loader: it installs
#                  or updates the dashboard app /data/homebrew/$(TITLE_ID)/ (FBNeo itself, icon included) and stays
#                  running as the helper that lets the app reach /data
#   make app    -> build/app/$(TITLE_ID)/     the app folder on its own (eboot.bin, sce_module/, sce_sys/)
#   make host   -> build/host/                Linux builds of the same code (PS5 calls faked by host/sce_host.cpp)
#   make test   -> host builds + tests/run-tests.sh
#   make dist   -> build/dist/FBNeoPS5-v$(VERSION).elf (the release name), + the ROM DAT
#   make dat    -> dat/fbneo-ps5-arcade.dat   the ROM DAT of the drivers built in (FBNeo's own DAT writer, on the host)
#   make send   -> sends FBNeoPS5.elf to $(PS5_HOST):$(PS5_PORT) with the SDK's prospero-deploy
#
# The layout is PS5SX2's (and Snes9x PS5's, Genesis Plus GX PS5's): eboot.bin is the emulator, a native PS5 title
# (the console gives the controller to the title in front only), and the payload is its installer and helper:
#   1. build/ps5/FBNeoPS5-helper.elf   the helper alone (payload); the app sends it to the ELF loader
#   2. build/app/$(TITLE_ID)/          eboot.bin = FBNeo's core (src/burn, src/cpu: core.mk, arcade drivers only) +
#                                      the PS5 frontend + the helper from step 1 (native title, signed);
#                                      sce_module/libc.prx; sce_sys/
#   3. build/ps5/FBNeoPS5.elf          installer + helper, with the app folder from step 2 built in (eboot.bin
#                                      zlib-compressed: FBNeo is big)
#
# Dependencies: the ps5-payload-dev SDK (v0.42 or newer, https://github.com/ps5-payload-dev/sdk) in
# $(PS5_PAYLOAD_SDK), with clang/lld 18 on the host; perl and python3 (FBNeo's generated sources).

PS5_PAYLOAD_SDK ?= /opt/ps5-payload-sdk
PS5_HOST ?= ps5
PS5_PORT ?= 9021
GPU ?= 1
APP_CORE_ARCHIVE = $(PS5_CORE_OUT)/libfbneo.a
VERSION ?= 2.5
TITLE_ID ?= PPSA99924
# where the app looks for its updates (Settings, SYSTEM, Updates): this repository's GitHub releases
UPDATE_REPO ?= MisterTemaki/FBNeo-PS5
APP_OUT := build/app/$(TITLE_ID)

HOST_CORE_OUT := build/host/core
PS5_CORE_OUT := build/ps5/core
include core.mk
CORE_VERSION := $(shell sed -n 's/^\#define VER_\(MAJOR\|MINOR\|BETA\|ALPHA\) *\([0-9]*\).*/\2/p' $(ROOT)/src/burn/version.h | paste -sd.)

# netfs: network shares as folders (SMB and NFS), from NES FCEUmm PS5 1.1 (Beetle PCE PS5 1.1.1's, Genesis Plus GX PS5
# 2.1.1's, Snes9x PS5's: thatboialex's design; netfs/netfs_backend.h). backend_smb.cpp / backend_nfs.cpp are the
# protocols; the stubs (which fail with "not built in") stand in for them in the netfs unit test.
NETFS_CORE_SRC := netfs/netfs_share.cpp netfs/netfs_core.cpp netfs/netfs_cache.cpp netfs/netfs_vfs.cpp netfs/netfs_wrap.cpp netfs/netfs_edit.cpp netfs/netfs_shims_ps5.cpp
# the libc calls netfs answers for /smb/... and /nfs/... paths (netfs/netfs_wrap.cpp has a __wrap_ function for each).
# They go into both links as --wrap, so a call anywhere in the app (minizip reading a set's zip, the 7z reader, the
# frontend, libc++'s file streams) lands in netfs first and is passed on to the real call when the path or handle is
# not netfs's. A set is read when it starts (its ROMs go into the driver's memory); nothing streams while it runs.
NETFS_WRAPPED := fopen fclose fread fseek fseeko ftell ftello rewind feof ferror clearerr \
	fileno fgetc getc ungetc fgets fflush setvbuf flockfile funlockfile open close read pread lseek fstat stat lstat \
	access realpath opendir readdir closedir
# glibc only: the console's libc has no 64-bit variants (off_t is 64 bits), and minizip maps its fopen64 calls to
# fopen on FreeBSD targets (frontend/third_party/ioapi.h), so a --wrap of these would leave __real_* undefined in the
# console link.
NETFS_WRAPPED_LFS64 := fopen64 fseeko64 ftello64 stat64 lstat64 fstat64 readdir64 open64 pread64 lseek64
# console only (netfs/netfs_shims_ps5.cpp): sockets made non-blocking (fcntl, then SO_NBIO), and a getaddrinfo that works
# in a native title
NETFS_WRAPPED_PS5 := fcntl getaddrinfo freeaddrinfo
NETFS_WRAP_LLD := $(foreach s,$(NETFS_WRAPPED) $(NETFS_WRAPPED_PS5),--wrap=$(s))
NETFS_WRAP_GCC := $(foreach s,$(NETFS_WRAPPED) $(NETFS_WRAPPED_LFS64),-Wl,--wrap=$(s))
NETFS_SRC := $(NETFS_CORE_SRC) netfs/backend_smb.cpp netfs/backend_nfs.cpp
# libsmb2 (57fea04) and libnfs (2d368ad), LGPL-2.1-or-later, vendored with their notices as Snes9x PS5, Genesis Plus GX
# PS5, Beetle PCE PS5 and NES FCEUmm PS5 have them (third_party/libsmb2/README.snes9xps5, third_party/libnfs/PATCHES.md).
# libsmb2 is built from a config.h of its folder (no CMake). It needs no PS4_PLATFORM: prospero-clang defines
# __FreeBSD__, which selects libsmb2's FreeBSD headers. Their fcntl and getaddrinfo calls reach the console shims
# through the --wrap list.
LIBSMB2 := third_party/libsmb2
LIBNFS := third_party/libnfs
LIBSMB2_SRC := $(sort $(wildcard $(LIBSMB2)/lib/*.c))
LIBNFS_SRC := $(sort $(foreach d,lib mount nfs nfs4 portmap nlm nsm rquota,$(wildcard $(LIBNFS)/$(d)/*.c)))
LIBSMB2_INC := -I$(LIBSMB2)/include -I$(LIBSMB2)/include/smb2 -I$(LIBSMB2)/lib
LIBSMB2_FLAGS := -I$(LIBSMB2) $(LIBSMB2_INC) -DHAVE_CONFIG_H -D_FILE_OFFSET_BITS=64 '-D_U_=__attribute__((unused))'
LIBNFS_FLAGS := -DHAVE_CONFIG_H -I$(LIBNFS) -I$(LIBNFS)/include -I$(LIBNFS)/include/nfsc \
	$(addprefix -I$(LIBNFS)/,mount nfs nfs4 nlm nsm portmap rquota)
# netfs/backend_smb.cpp includes libsmb2's headers as system headers (they are not ours to keep -Werror clean)
%/port/netfs/backend_smb.o: EXTRA_FLAGS = $(patsubst -I%,-isystem %,$(LIBSMB2_INC))
%/port/netfs/backend_nfs.o: EXTRA_FLAGS = $(LIBNFS_FLAGS)

# 2.0: ROM sets in a .7z (frontend/fe_7z.cpp, NES FCEUmm PS5's reader), with FBNeo's own LZMA SDK, src/dep/libs/lib7z
# (25.01, public domain, unchanged): its C 7z decoder only, no threads, no AES (an encrypted archive is refused), no
# assembler. FBNeo's src/burner/un7z.cpp is not used (fe_burn.cpp says why). The core's libchdr has an LZMA decoder of
# its own whose names are CHDR_-prefixed; lib7z/names.ok stops the build if a name these objects define is defined by
# any other object of the app too.
LIB7Z := $(ROOT)/src/dep/libs/lib7z
LIB7Z_SRC := $(addprefix $(LIB7Z)/,7zArcIn.c 7zBuf.c 7zCrc.c 7zCrcOpt.c 7zDec.c 7zStream.c Bcj2.c Bra.c Bra86.c BraIA64.c \
	Delta.c Lzma2Dec.c LzmaDec.c Ppmd7.c Ppmd7Dec.c)
LIB7Z_DEFS := -DZ7_ST -DZ7_PPMD_SUPPORT -DZ7_EXTRACT_ONLY
LIB7Z_FLAGS := $(LIB7Z_DEFS) -I$(LIB7Z) -w
%/port/frontend/fe_7z.o: EXTRA_FLAGS = $(LIB7Z_DEFS) -isystem $(LIB7Z)
# no global name of the decoder's objects may be defined anywhere else in the app (another LZMA SDK copy)
# Clang ASan emits a shared common bookkeeping symbol, not a lib7z export.
define LIB7Z_NAMES_CHECK
	@$(1) -g --defined-only $(2) | awk 'NF==3 && $$3 != "___asan_globals_registered" {print $$3}' | sort -u >$@.mine; \
	$(1) -g --defined-only $(3) 2>/dev/null | awk 'NF==3 && $$3 != "___asan_globals_registered" {print $$3}' | sort -u >$@.others; \
	dup=$$(comm -12 $@.mine $@.others); rm -f $@.mine $@.others; \
	if [ -n "$$dup" ]; then echo "lib7z: names defined twice in the app: $$dup"; exit 1; fi
	@touch $@
endef

# the app (eboot.bin): the PS5 layer and the frontend
EMU_SRC := coreorbis/main-boot.cpp \
	coreorbis/orbis-shims/orbis_paths.cpp coreorbis/orbis-shims/ProsperoNotify.cpp \
	coreorbis/orbis-shims/ProsperoVideo.cpp coreorbis/orbis-shims/ProsperoAudio.cpp \
	coreorbis/orbis-shims/ProsperoGpu.cpp \
	coreorbis/orbis-shims/ProsperoInput.cpp coreorbis/orbis-shims/ProsperoJailbreak.cpp \
	coreorbis/orbis-shims/ProsperoCrash.cpp coreorbis/orbis-shims/ProsperoCrt.cpp coreorbis/orbis-shims/ProsperoUpdate.cpp \
	frontend/fe_netplay.cpp frontend/fe_emu.cpp frontend/fe_menu.cpp frontend/fe_settings.cpp frontend/fe_i18n.cpp frontend/fe_text.cpp \
	frontend/fe_games.cpp frontend/fe_http.cpp frontend/fe_covers.cpp frontend/fe_shelf.cpp \
	frontend/fe_prefetch.cpp frontend/fe_coverfetch.cpp frontend/fe_coverworker.cpp \
	frontend/fe_netscreen.cpp frontend/fe_osk.cpp frontend/fe_ui.cpp frontend/fe_7z.cpp frontend/fe_hdd.cpp frontend/fe_favs.cpp \
	frontend/fe_border.cpp frontend/fe_borderimg.cpp frontend/fe_borderfetch.cpp \
	$(NETFS_SRC)
# the glue that talks to the core (built with the core's headers and defines)
GLUE_SRC := frontend/fe_burn.cpp core/burn_frontend.cpp
# minizip (zlib licence) for the ROM-set zips, built as C with FBNeo's zlib
EMU_C_SRC := frontend/third_party/unzip.c frontend/third_party/ioapi.c
# the payloads: the helper, and the installer (= helper + install, with zlib's inflate for the compressed eboot)
# (the helper also downloads the covers in the background: fe_coverworker.cpp, with the app's HTTPS code; 2.2:
# ProsperoAppPlace.cpp, where the console runs the app from, reads the mount table there -- statfs / getfsstat, from
# libkernel_sys, which only a payload may load: the app's eboot never links it, tools/check_imports.py checks)
HELPER_SRC := coreorbis/orbis-shims/orbis_paths.cpp coreorbis/orbis-shims/ProsperoNotify.cpp \
	coreorbis/orbis-shims/ProsperoHelper.cpp coreorbis/orbis-shims/ProsperoMigrate.cpp coreorbis/orbis-shims/ProsperoCrash.cpp \
	coreorbis/orbis-shims/ProsperoUpdate.cpp coreorbis/orbis-shims/ProsperoAppPlace.cpp \
	frontend/fe_http.cpp frontend/fe_coverfetch.cpp frontend/fe_coverworker.cpp frontend/fe_tlshttp.cpp
# the helper's own HTTPS (fe_tlshttp.cpp): Mbed TLS 3.6 (Apache-2.0), with fe_mbedtls_config.h on its default settings
MBEDTLS := frontend/third_party/mbedtls
MBEDTLS_SRC := $(sort $(wildcard $(MBEDTLS)/library/*.c))
MBEDTLS_FLAGS := -I$(MBEDTLS)/include -Ifrontend '-DMBEDTLS_USER_CONFIG_FILE="fe_mbedtls_config.h"'
INSTALLER_SRC := installer/installer_main.cpp $(HELPER_SRC) coreorbis/orbis-shims/ProsperoInstall.cpp
INFLATE_C_SRC := $(addprefix $(ROOT)/src/dep/libs/zlib/,adler32.c crc32.c inffast.c inflate.c inftrees.c uncompr.c zutil.c)

INCS := -Inetfs -Icoreorbis/include-orbis -Icoreorbis/orbis-shims -Ifrontend -Ips5-slang-gpu/include -isystem $(ROOT)/src/dep/libs/zlib
GLUE_INCS = $(CORE_INCS) -Ifrontend -Ifrontend/third_party -Icoreorbis/include-orbis
NETPLAY_BUILD_ID := $(shell python3 tools/netplay_build_id.py)
ifeq ($(strip $(NETPLAY_BUILD_ID)),)
$(error Could not compute the netplay build identity)
endif
DEFS := -DFBNEO_NETPLAY_BUILD_ID='"$(NETPLAY_BUILD_ID)"' -DFBNEO_PS5_VERSION='"$(VERSION)"' -DFBNEO_CORE_VERSION='"$(CORE_VERSION)"' -DFBNEO_TITLE_ID='"$(TITLE_ID)"' -DFBNEO_UPDATE_REPO='"$(UPDATE_REPO)"'
DEFS += -DFBNEO_GPU=$(GPU)
# 2.2 (Snes9x PS5 2.10's): every object built with DEFS depends on this file, which changes only when one of those values
# changes. Up to 2.1 a new VERSION (or TITLE_ID, UPDATE_REPO) rebuilt nothing: a release built over an earlier build kept
# the old version in the eboot and the payloads (the version the app tells the helper, the installer's notification, the
# shelf's line). The file is written while the Makefile is read (by make -n too), only when its text differs ...
DEFS_STAMP := build/defs.stamp
DEFS_TEXT := $(VERSION) $(TITLE_ID) $(UPDATE_REPO) $(CORE_VERSION) $(NETPLAY_BUILD_ID) gpu=$(GPU)
ifneq ($(shell cat $(DEFS_STAMP) 2>/dev/null),$(DEFS_TEXT))
$(shell mkdir -p build && printf '%s\n' '$(DEFS_TEXT)' >$(DEFS_STAMP))
endif
# ... and made again when something removed it after the Makefile was read (make clean ps5: clean deletes build/)
$(DEFS_STAMP):
	@mkdir -p $(dir $@) && printf '%s\n' '$(DEFS_TEXT)' >$@
MINIZIP_FLAGS := -DNOUNCRYPT -I$(ROOT)/src/dep/libs/zlib -w
PORT_WARN := -Wall -Wextra -Werror -Wno-unused-parameter -Wno-missing-field-initializers
GLUE_WARN := -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-write-strings

# stb_image in fe_covers.o has warnings of its own
%/port/frontend/fe_covers.o: EXTRA_FLAGS = -Wno-error -Wno-sign-compare -Wno-unused-but-set-variable -Wno-implicit-fallthrough
# the borders (2.6, fbneo-ps5#8): the built-in frame is embedded in fe_border.o (tools/make_default_border.py), the names of the
# borders The Bezel Project has in fe_borderfetch.o (tools/make_border_index.py; the pictures are downloaded); stb_image in
# fe_borderimg.o
%/port/frontend/fe_border.o: EXTRA_FLAGS = -DBORDER_DEFAULT_PNG='"$(abspath frontend/assets/borders/default.png)"'
%/port/frontend/fe_border.o: frontend/assets/borders/default.png
%/port/frontend/fe_borderfetch.o: EXTRA_FLAGS = -DBORDER_INDEX_TXT='"$(abspath frontend/data/border-index.txt)"'
%/port/frontend/fe_borderfetch.o: frontend/data/border-index.txt
%/port/frontend/fe_borderimg.o: EXTRA_FLAGS = -Wno-error -Wno-sign-compare -Wno-unused-but-set-variable -Wno-implicit-fallthrough
# the UI fonts (PS5SX2's: PCSX2's Roboto Regular and PromptFont; Font Awesome's brands) built into fe_text.o
%/port/frontend/fe_text.o: EXTRA_FLAGS = -DFE_FONT_DIR='"$(abspath frontend/assets/fonts)"' -Wno-error -Wno-sign-compare -Wno-unused-function
# the helper's HTTPS client: Mbed TLS's headers, and Mozilla's CA list built in
%/port/frontend/fe_tlshttp.o: EXTRA_FLAGS = $(MBEDTLS_FLAGS) -DCACERT_PEM='"$(abspath frontend/data/cacert.pem)"'
# the helper payload is installer_main.cpp without the install step
%/port/installer/helper_main.o: EXTRA_FLAGS = -DFBNEO_HELPER_ONLY

# What an object is built from besides its own source and headers, for both builds. 2.2 (Snes9x PS5 2.10's): explicit
# targets. Up to 2.1 these were pattern rules without a recipe (%/port/frontend/fe_text.o: frontend/assets/...), which add
# no prerequisite to the rule that builds the object: a new font, CA list or 7z header left the old one in the eboot.
PS5_OUT := build/ps5
HOST_OUT := build/host
define OBJ_DEPS
$(PS5_OUT)/port/$(1).o $(HOST_OUT)/port/$(1).o: $(2)
endef
$(eval $(call OBJ_DEPS,frontend/fe_text,frontend/assets/fonts/Roboto-Regular.ttf frontend/assets/fonts/promptfont.otf frontend/assets/fonts/fa-brands-400.otf))
$(eval $(call OBJ_DEPS,frontend/fe_tlshttp,frontend/data/cacert.pem frontend/fe_mbedtls_config.h))
$(eval $(call OBJ_DEPS,frontend/fe_7z,$(wildcard $(LIB7Z)/*.h)))

# ---------------- PS5 ----------------
PS5_CC  := $(PS5_PAYLOAD_SDK)/bin/prospero-clang
PS5_CXX := $(PS5_PAYLOAD_SDK)/bin/prospero-clang++
# The PS5's CPU is Zen 2 (PS5SX2 builds with the same -march). The core at -O2: -O3 makes it much bigger for little.
PS5_OPT := -O3 -fPIC -march=znver2 -fno-strict-aliasing
PS5_CORE_OPT := -O2 -fPIC -march=znver2 -fno-strict-aliasing -Wno-c++11-narrowing
# the payload SDK's network libraries (its http2_get sample's), for the helper's cover downloads
PS5_PAYLOAD_LIBS := -lkernel_sys -lSceNet -lSceNetCtl -lSceSsl -lSceHttp2 -lpthread

$(eval $(call core_rules,$(PS5_CORE_OUT),$(PS5_CC),$(PS5_CXX),$(PS5_CORE_OPT)))

PS5_EMU_OBJ := $(patsubst %.cpp,$(PS5_OUT)/port/%.o,$(EMU_SRC)) $(patsubst %.c,$(PS5_OUT)/port/%.o,$(EMU_C_SRC)) \
	$(patsubst %.cpp,$(PS5_OUT)/glue/%.o,$(GLUE_SRC))
PS5_MBEDTLS_OBJ := $(patsubst $(MBEDTLS)/library/%.c,$(PS5_OUT)/mbedtls/%.o,$(MBEDTLS_SRC))
PS5_HELPER_OBJ := $(PS5_OUT)/port/installer/helper_main.o $(patsubst %.cpp,$(PS5_OUT)/port/%.o,$(HELPER_SRC)) $(PS5_MBEDTLS_OBJ)
PS5_INSTALLER_OBJ := $(patsubst %.cpp,$(PS5_OUT)/port/%.o,$(INSTALLER_SRC)) $(PS5_MBEDTLS_OBJ) \
	$(patsubst $(ROOT)/%.c,$(PS5_OUT)/inflate/%.o,$(INFLATE_C_SRC))
PS5_LIBSMB2_OBJ := $(patsubst $(LIBSMB2)/%.c,$(PS5_OUT)/libsmb2/%.o,$(LIBSMB2_SRC))
PS5_LIBNFS_OBJ := $(patsubst $(LIBNFS)/%.c,$(PS5_OUT)/libnfs/%.o,$(LIBNFS_SRC))
PS5_LIB7Z_OBJ := $(patsubst $(LIB7Z)/%.c,$(PS5_OUT)/lib7z/%.o,$(LIB7Z_SRC))

ps5: $(PS5_OUT)/FBNeoPS5.elf
core-ps5: $(PS5_CORE_OUT)/libfbneo.a

$(PS5_OUT)/mbedtls/%.o: $(MBEDTLS)/library/%.c frontend/fe_mbedtls_config.h
	@mkdir -p $(dir $@)
	$(PS5_CC) -Os -fPIC -march=znver2 $(MBEDTLS_FLAGS) -c -o $@ $<

$(PS5_OUT)/port/%.o: %.c
	@mkdir -p $(dir $@)
	$(PS5_CC) $(PS5_OPT) $(MINIZIP_FLAGS) -c -o $@ $<

$(PS5_OUT)/inflate/%.o: $(ROOT)/%.c
	@mkdir -p $(dir $@)
	$(PS5_CC) $(PS5_OPT) -I$(ROOT)/src/dep/libs/zlib -w -c -o $@ $<

$(PS5_OUT)/port/%.o: %.cpp coreorbis/include-orbis/*.h coreorbis/orbis-shims/*.h frontend/*.h netfs/*.h $(DEFS_STAMP)
	@mkdir -p $(dir $@)
	$(PS5_CXX) -std=c++17 $(PS5_OPT) $(DEFS) $(INCS) $(PORT_WARN) $(EXTRA_FLAGS) -c -o $@ $<

$(PS5_OUT)/libsmb2/%.o: $(LIBSMB2)/%.c
	@mkdir -p $(dir $@)
	$(PS5_CC) -O2 -fPIC -march=znver2 $(LIBSMB2_FLAGS) -w -c -o $@ $<

$(PS5_OUT)/libnfs/%.o: $(LIBNFS)/%.c
	@mkdir -p $(dir $@)
	$(PS5_CC) -O2 -fPIC -march=znver2 $(LIBNFS_FLAGS) -w -c -o $@ $<

$(PS5_OUT)/lib7z/%.o: $(LIB7Z)/%.c $(wildcard $(LIB7Z)/*.h)
	@mkdir -p $(dir $@)
	$(PS5_CC) $(PS5_OPT) $(LIB7Z_FLAGS) -c -o $@ $<
$(PS5_OUT)/lib7z/names.ok: $(PS5_LIB7Z_OBJ) $(PS5_EMU_OBJ) $(PS5_LIBSMB2_OBJ) $(PS5_LIBNFS_OBJ) $(PS5_CORE_OUT)/libfbneo.a
	$(call LIB7Z_NAMES_CHECK,$(PS5_PAYLOAD_SDK)/bin/llvm-nm,$(PS5_LIB7Z_OBJ),$(PS5_EMU_OBJ) $(PS5_LIBSMB2_OBJ) $(PS5_LIBNFS_OBJ) $(PS5_CORE_OUT)/libfbneo.a)

$(PS5_OUT)/glue/%.o: %.cpp frontend/fe_burn.h frontend/fe_7z.h $(DEFS_STAMP) | $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(PS5_CXX) -std=gnu++17 $(PS5_CORE_OPT) $(DEFS) $(CORE_DEFS) $(GLUE_INCS) $(GLUE_WARN) -fsigned-char -c -o $@ $<

$(PS5_OUT)/port/installer/helper_main.o: installer/installer_main.cpp coreorbis/include-orbis/*.h coreorbis/orbis-shims/*.h $(DEFS_STAMP)
	@mkdir -p $(dir $@)
	$(PS5_CXX) -std=c++17 $(PS5_OPT) $(DEFS) $(INCS) $(PORT_WARN) $(EXTRA_FLAGS) -c -o $@ $<

# 1. the helper payload (built into the app, which sends it to the ELF loader when no helper answers)
$(PS5_OUT)/FBNeoPS5-helper.elf: $(PS5_HELPER_OBJ)
	$(PS5_CXX) -o $@ $^ $(PS5_PAYLOAD_LIBS)

$(PS5_OUT)/helper_data.o: coreorbis/orbis-shims/helper_data.cpp coreorbis/orbis-shims/ProsperoJailbreak.h $(PS5_OUT)/FBNeoPS5-helper.elf $(DEFS_STAMP)
	$(PS5_CXX) -std=c++17 $(PS5_OPT) $(DEFS) $(INCS) $(PORT_WARN) -DHELPER_ELF='"$(abspath $(PS5_OUT)/FBNeoPS5-helper.elf)"' -c -o $@ $<

# 3. the installer + helper, with the app folder built in; eboot.bin as tools/pack_file.py packs it (zlib)
APP_FILES = $(APP_OUT)/eboot.bin $(APP_OUT)/sce_sys/param.json $(APP_OUT)/sce_sys/icon0.png $(APP_OUT)/sce_sys/pic0.dds \
	$(APP_OUT)/sce_sys/pic1.dds \
	$(APP_OUT)/sce_module/libc.prx $(APP_OUT)/NOTICES-GPU.txt
GPU_NOTICE_FILES := ps5-slang-gpu/LICENSE ps5-slang-gpu/third_party/glslang/LICENSE.txt \
	ps5-slang-gpu/third_party/stb/LICENSE gpu-platform/LICENSE \
	gpu-platform/third_party/compiler-rt-18.1.8/LICENSE.TXT gpu-platform/RADV-NOTICES.txt
build/app/NOTICES-GPU.txt: tools/make_gpu_notices.py $(GPU_NOTICE_FILES)
	python3 -B tools/make_gpu_notices.py $@ $(GPU_NOTICE_FILES)
$(APP_OUT)/NOTICES-GPU.txt: build/app/NOTICES-GPU.txt
	@mkdir -p $(@D)
	cp $< $@
build/app/eboot.bin.z: $(APP_OUT)/eboot.bin tools/pack_file.py
	python3 tools/pack_file.py $< $@
build/app/%.dds.z: $(APP_OUT)/sce_sys/%.dds tools/pack_file.py
	python3 tools/pack_file.py $< $@
APP_DATA_DEFS = -DAPP_EBOOT_Z='"$(abspath build/app/eboot.bin.z)"' -DAPP_PARAM='"$(abspath $(APP_OUT)/sce_sys/param.json)"' \
	-DAPP_ICON0='"$(abspath $(APP_OUT)/sce_sys/icon0.png)"' -DAPP_PIC0_Z='"$(abspath build/app/pic0.dds.z)"' \
	-DAPP_LIBC='"$(abspath $(APP_OUT)/sce_module/libc.prx)"' -DAPP_GPU_NOTICES='"$(abspath build/app/NOTICES-GPU.txt)"'

$(PS5_OUT)/install_data.o: coreorbis/orbis-shims/install_data.cpp coreorbis/orbis-shims/ProsperoInstall.h $(APP_FILES) \
		build/app/eboot.bin.z build/app/pic0.dds.z $(DEFS_STAMP)
	$(PS5_CXX) -std=c++17 $(PS5_OPT) $(DEFS) $(INCS) $(PORT_WARN) $(APP_DATA_DEFS) -c -o $@ $<

$(PS5_OUT)/FBNeoPS5.elf: $(PS5_INSTALLER_OBJ) $(PS5_OUT)/install_data.o
	$(PS5_CXX) -o $@ $^ $(PS5_PAYLOAD_LIBS)
	@echo "built $@ ($$(stat -c %s $@) bytes)"

# the release file, named with the version: build/dist/FBNeoPS5-v$(VERSION).elf
DIST := build/dist
# + the app folder as a stored zip with its manifest (FBNeoPS5-v$(VERSION)-$(TITLE_ID).zip): attach it to the GitHub
# release tagged v$(VERSION), so the app can update itself (Settings, SYSTEM, Updates)
dist: $(PS5_OUT)/FBNeoPS5.elf $(APP_FILES)
	@mkdir -p $(DIST)
	cp $< $(DIST)/FBNeoPS5-v$(VERSION).elf
	python3 -B tools/check_installer_payload.py $(DIST)/FBNeoPS5-v$(VERSION).elf $(APP_OUT)
	python3 tools/make_release_zip.py $(APP_OUT) $(TITLE_ID) $(DIST)/FBNeoPS5-v$(VERSION)-$(TITLE_ID).zip
	cp $(DAT) $(DIST)/FBNeoPS5-v$(VERSION)-arcade.dat
	@ls -l $(DIST)

send: $(PS5_OUT)/FBNeoPS5.elf
	$(PS5_PAYLOAD_SDK)/bin/prospero-deploy -h $(PS5_HOST) -p $(PS5_PORT) $<

# ---------------- the app (eboot.bin = FBNeo) ----------------
# 2. A native PS5 title linked the way PS5SX2 links its eboot (ps5/coreorbis/link-vk.sh): the boilerplate's
# app_crt.cpp (_start -> _init_env -> main) and app_cpp_runtime.cpp, the emulator's objects, a PIE laid out by
# ps5-pie.ld (+ PS5SX2's ehframe.ld) against the SDK's system-module stubs and its static libc++/libc++abi/
# libunwind/libc, every defined symbol local (PS5SX2's genmap.py result: localize.map); then ps5-native-tool link
# (SCE dynamic tables, process parameters) and self --sign. The folder carries sce_module/libc.prx, the C runtime
# module a native title needs (without it the console stops the app with PRX_SCE_MODULE_LOAD_ERROR, 0xa0020102).
NATIVE := proto/native
NATIVE_TOOL := $(NATIVE)/build/host/ps5-native-tool
LIBC_BUILDER := $(NATIVE)/build/host/libc-builder
LLD ?= ld.lld
NATIVE_CLANG = PS5_PAYLOAD_SDK=$(PS5_PAYLOAD_SDK) sh $(NATIVE)/tooling/prospero-clang18
SDK_LIB := $(PS5_PAYLOAD_SDK)/target/lib
# every system-module stub but the two PS5SX2 leaves out (link-vk.sh), and not libkernel_sys / libkernel_web either
# (2.2, Snes9x PS5 2.10's): a title can't load them (Media Player Classic PS5 1.5 picked libkernel_sys up through statfs
# and crashed at launch); with them left out such a symbol is a link error. tools/check_imports.py checks the result.
APP_STUBS = $(filter-out %/libScePosixForWebKit.so %/libSceGLSlimVSH.so %/libkernel_sys.so %/libkernel_web.so,\
	$(sort $(wildcard $(SDK_LIB)/*.so)))

$(NATIVE_TOOL): $(NATIVE)/tooling/native/native_app_builder.cpp $(NATIVE)/tooling/native/elf_object.cpp \
		$(NATIVE)/tooling/native/self_container.cpp $(NATIVE)/tooling/native/sce_module_writer.cpp
	@mkdir -p $(dir $@)
	$(HOST_CXX_NATIVE) -std=c++20 -O2 -o $@ $^ -lz
HOST_CXX_NATIVE ?= clang++

$(LIBC_BUILDER): $(NATIVE)/tooling/native/libc_builder.cpp
	@mkdir -p $(dir $@)
	$(HOST_CXX_NATIVE) -std=c++20 -O2 -Wall -Wextra -Werror -o $@ $<

# sce_module/libc.prx, deterministic: it must match the published digest (proto/native/libc.prx.sha256)
build/app/libc.prx: $(LIBC_BUILDER) $(NATIVE_TOOL) $(wildcard $(NATIVE)/tooling/native/runtime/*.txt)
	@mkdir -p $(dir $@)
	$(LIBC_BUILDER) $(NATIVE)/tooling/native/runtime/api-surface.txt $(NATIVE)/tooling/native/runtime/imports.txt build/app/libc.raw.elf
	$(NATIVE_TOOL) self --sign --in build/app/libc.raw.elf --out $@
	cd build/app && sha256sum --check --strict $(abspath $(NATIVE)/libc.prx.sha256)

$(APP_OUT)/sce_module/libc.prx: build/app/libc.prx
	@mkdir -p $(dir $@)
	cp $< $@

app: $(APP_FILES)

# app_cpp_runtime.cpp (operator new / delete) with exceptions (2.2, Snes9x PS5 2.10's, as Stella PS5 1.0.2): a failed
# allocation throws std::bad_alloc, as the C++ standard says, instead of stopping the app with SIGILL; the eboot's C++
# runtime is whole (below), so the throw reaches the catch the code has for it (a Killer Instinct start that runs out of
# memory, a damaged state), or std::terminate, which the crash log reports
APP_CRT_EH_app_crt := -fno-exceptions
APP_CRT_EH_app_cpp_runtime := -fexceptions
build/app/app_crt.o build/app/app_cpp_runtime.o: build/app/%.o: $(NATIVE)/tooling/native/%.cpp
	@mkdir -p $(dir $@)
	$(NATIVE_CLANG) -std=c++20 -O2 -Wall -Wextra $(APP_CRT_EH_$*) -fno-rtti -ffunction-sections -fdata-sections \
		-c -o $@ $<

EBOOT_OBJS = build/app/app_crt.o build/app/app_cpp_runtime.o $(PS5_EMU_OBJ) $(PS5_LIBSMB2_OBJ) $(PS5_LIBNFS_OBJ) \
	$(PS5_LIB7Z_OBJ) $(PS5_OUT)/helper_data.o
# 2.2 (Snes9x PS5 2.10's, "lesson 2"): the C++ runtime is the eboot's own, whole: libc++, libc++abi (__cxa_throw, the
# personality routine, the type_info vtables) and libunwind (which finds the FDEs through ehframe.ld's
# __eh_frame_hdr_start), named before the system stubs. Up to 2.1 they came after them, and libSceLibcInternal's stub won
# the personality routine, __cxa_get_globals and the type_info / std exception vtables while __cxa_throw and the
# unwinder were static: the mix Stella PS5 1.0 crashed with at its first throw. tools/check_imports.py refuses any C++
# runtime import, any module outside the allow-list and any symbol only libkernel_sys / libkernel_web has.
# tools/check_syscalls.py (the final review of 2.2): the link traces (-y) every function of the SDK's libc.a(syscalls.o),
# the payload SDK's raw system calls; the PIE may call none of them (2.2's first build took link() from it).
build/app/fbneo-pie.elf: $(EBOOT_OBJS) $(PS5_CORE_OUT)/libfbneo.a $(NATIVE)/tooling/native/ps5-pie.ld \
		$(NATIVE)/tooling/native/ehframe.ld $(NATIVE)/tooling/native/app-symbols.map $(NATIVE)/tooling/native/localize.map \
		$(PS5_OUT)/lib7z/names.ok tools/check_imports.py tools/check_syscalls.py
	python3 tools/check_syscalls.py rsp $(SDK_LIB)/libc.a build/app/syscalls-y.rsp
	$(LLD) -m elf_x86_64 -pie -z max-page-size=0x4000 --hash-style=gnu \
		-T $(NATIVE)/tooling/native/ps5-pie.ld -T $(NATIVE)/tooling/native/ehframe.ld --eh-frame-hdr \
		--version-script $(NATIVE)/tooling/native/app-symbols.map --version-script $(NATIVE)/tooling/native/localize.map \
		-e _start --no-dynamic-linker $(NETFS_WRAP_LLD) $(GPU_LINK_FLAGS) -o $@ $(EBOOT_OBJS) $(APP_CORE_ARCHIVE) $(GPU_LINK_INPUTS) \
		$(SDK_LIB)/libc++.a $(SDK_LIB)/libc++abi.a $(SDK_LIB)/libunwind.a \
		--as-needed $(APP_STUBS) -L $(SDK_LIB) $(SDK_LIB)/libc.a -lpthread @build/app/syscalls-y.rsp >build/app/fbneo-pie.trace
	python3 tools/check_imports.py $@ $(SDK_LIB) $(GPU_IMPORT_STUBS) || { rm -f $@; exit 1; }
	python3 tools/check_syscalls.py check build/app/fbneo-pie.trace || { rm -f $@; exit 1; }
	$(GPU_LINK_VERIFY)

build/app/eboot.elf: build/app/fbneo-pie.elf $(NATIVE_TOOL)
	$(NATIVE_TOOL) link --in $< --out $@ --stub-dir $(SDK_LIB) --module-sdk 0x02000009 \
		--companion-sdk 0x08050001 --file-name eboot.elf
	python3 tools/prepare_console_elf.py --input $@ --output build/app/eboot-console-ready.elf

$(APP_OUT)/eboot.bin: build/app/eboot.elf $(NATIVE_TOOL)
	@mkdir -p $(dir $@)
	$(NATIVE_TOOL) self --sign --in $< --out $@ --magic 0x1D3D154F
	$(NATIVE_TOOL) self --inspect --file $@

$(APP_OUT)/sce_sys/param.json: app/sce_sys/param.json
	@mkdir -p $(dir $@)
	sed 's/PPSA99924/$(TITLE_ID)/g' $< > $@

$(APP_OUT)/sce_sys/%.png: app/sce_sys/%.png
	@mkdir -p $(dir $@)
	cp $< $@

# pic0.dds (the home screen's background while the icon is selected) and pic1.dds (the launch background):
# 3840x2160 BC7_UNORM DX10 DDS without mipmaps, made from app/sce_sys/background-source.png (tools/make_art.py)
$(APP_OUT)/sce_sys/%.dds: app/sce_sys/%.dds
	@mkdir -p $(dir $@)
	cp $< $@

# ---------------- host ----------------
HOST_CC ?= gcc
HOST_CXX ?= g++
HOST_SAN ?= -fsanitize=address,undefined -fno-omit-frame-pointer
# no _FORTIFY_SOURCE: it turns fread/fgets/read into __fread_chk/..., which --wrap (netfs) does not see
HOST_OPT := -O1 -g -mavx2 -fno-strict-aliasing -U_FORTIFY_SOURCE
# the core: AddressSanitizer only (UBSan would report the drivers' deliberate shifts and unaligned reads)
HOST_CORE_SAN ?= -fsanitize=address -fno-omit-frame-pointer
$(eval $(call core_rules,$(HOST_CORE_OUT),$(HOST_CC),$(HOST_CXX),-O1 -g1 $(HOST_CORE_SAN)))

HOST_EMU_OBJ := $(patsubst %.cpp,$(HOST_OUT)/port/%.o,$(EMU_SRC) host/sce_host.cpp host/netfs_dirbackend.cpp) \
	$(patsubst %.c,$(HOST_OUT)/port/%.o,$(EMU_C_SRC)) $(patsubst %.cpp,$(HOST_OUT)/glue/%.o,$(GLUE_SRC))
HOST_MBEDTLS_OBJ := $(patsubst $(MBEDTLS)/library/%.c,$(HOST_OUT)/mbedtls/%.o,$(MBEDTLS_SRC))
HOST_HELPER_OBJ := $(HOST_OUT)/port/installer/helper_main.o $(patsubst %.cpp,$(HOST_OUT)/port/%.o,$(HELPER_SRC) host/sce_host.cpp) \
	$(HOST_MBEDTLS_OBJ)
HOST_INSTALLER_OBJ := $(patsubst %.cpp,$(HOST_OUT)/port/%.o,$(INSTALLER_SRC) host/sce_host.cpp) $(HOST_MBEDTLS_OBJ) \
	$(patsubst $(ROOT)/%.c,$(HOST_OUT)/inflate/%.o,$(INFLATE_C_SRC))
HOST_LIBSMB2_OBJ := $(patsubst $(LIBSMB2)/%.c,$(HOST_OUT)/libsmb2/%.o,$(LIBSMB2_SRC))
HOST_LIBNFS_OBJ := $(patsubst $(LIBNFS)/%.c,$(HOST_OUT)/libnfs/%.o,$(LIBNFS_SRC))
HOST_LIB7Z_OBJ := $(patsubst $(LIB7Z)/%.c,$(HOST_OUT)/lib7z/%.o,$(LIB7Z_SRC))

core-host: $(HOST_CORE_OUT)/libfbneo.a
host: $(HOST_OUT)/fbneo-ps5-host $(HOST_OUT)/fbneo-ps5-installer $(HOST_OUT)/fbneo-ps5-helper $(HOST_OUT)/fbneo_headless
headless: $(HOST_OUT)/fbneo_headless

$(HOST_OUT)/mbedtls/%.o: $(MBEDTLS)/library/%.c frontend/fe_mbedtls_config.h
	@mkdir -p $(dir $@)
	$(HOST_CC) -O2 -g1 $(MBEDTLS_FLAGS) -c -o $@ $<

$(HOST_OUT)/port/%.o: %.c
	@mkdir -p $(dir $@)
	$(HOST_CC) $(HOST_OPT) $(MINIZIP_FLAGS) -c -o $@ $<

$(HOST_OUT)/inflate/%.o: $(ROOT)/%.c
	@mkdir -p $(dir $@)
	$(HOST_CC) $(HOST_OPT) -I$(ROOT)/src/dep/libs/zlib -w -c -o $@ $<

$(HOST_OUT)/port/%.o: %.cpp coreorbis/include-orbis/*.h coreorbis/orbis-shims/*.h frontend/*.h netfs/*.h $(DEFS_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(DEFS) $(INCS) $(PORT_WARN) $(EXTRA_FLAGS) -c -o $@ $<

$(HOST_OUT)/libsmb2/%.o: $(LIBSMB2)/%.c
	@mkdir -p $(dir $@)
	$(HOST_CC) -O2 -g1 -D_GNU_SOURCE $(LIBSMB2_FLAGS) -w -c -o $@ $<

$(HOST_OUT)/libnfs/%.o: $(LIBNFS)/%.c
	@mkdir -p $(dir $@)
	$(HOST_CC) -O2 -g1 $(LIBNFS_FLAGS) -w -c -o $@ $<

# the 7z decoder under AddressSanitizer too (it reads archives from anywhere; UBSan would report its unaligned reads)
$(HOST_OUT)/lib7z/%.o: $(LIB7Z)/%.c $(wildcard $(LIB7Z)/*.h)
	@mkdir -p $(dir $@)
	$(HOST_CC) -fPIC $(HOST_OPT) $(HOST_CORE_SAN) $(LIB7Z_FLAGS) -c -o $@ $<
$(HOST_OUT)/lib7z/names.ok: $(HOST_LIB7Z_OBJ) $(HOST_EMU_OBJ) $(HOST_LIBSMB2_OBJ) $(HOST_LIBNFS_OBJ) $(HOST_CORE_OUT)/libfbneo.a
	$(call LIB7Z_NAMES_CHECK,nm,$(HOST_LIB7Z_OBJ),$(HOST_EMU_OBJ) $(HOST_LIBSMB2_OBJ) $(HOST_LIBNFS_OBJ) $(HOST_CORE_OUT)/libfbneo.a)

$(HOST_OUT)/glue/%.o: %.cpp frontend/fe_burn.h frontend/fe_7z.h $(DEFS_STAMP) | $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=gnu++17 $(HOST_OPT) $(HOST_SAN) $(DEFS) $(CORE_DEFS) $(GLUE_INCS) $(GLUE_WARN) -fsigned-char -c -o $@ $<

$(HOST_OUT)/port/installer/helper_main.o: installer/installer_main.cpp coreorbis/include-orbis/*.h coreorbis/orbis-shims/*.h $(DEFS_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(DEFS) $(INCS) $(PORT_WARN) $(EXTRA_FLAGS) -c -o $@ $<

# The host installer carries a stand-in app folder (tests/fake-eboot.bin, packed as the real one, and
# tests/fake-libc.prx + the real param/icon/pic); the host app carries the host helper, which it hands to a fake
# ELF loader in the tests.
$(HOST_OUT)/fake-eboot.bin.z: tests/fake-eboot.bin tools/pack_file.py
	@mkdir -p $(dir $@)
	python3 tools/pack_file.py $< $@
$(HOST_OUT)/%.dds.z: app/sce_sys/%.dds tools/pack_file.py
	@mkdir -p $(dir $@)
	python3 tools/pack_file.py $< $@
HOST_APP_DEFS = -DAPP_EBOOT_Z='"$(abspath $(HOST_OUT)/fake-eboot.bin.z)"' -DAPP_PARAM='"$(abspath app/sce_sys/param.json)"' \
	-DAPP_ICON0='"$(abspath app/sce_sys/icon0.png)"' -DAPP_PIC0_Z='"$(abspath $(HOST_OUT)/pic0.dds.z)"' \
	-DAPP_LIBC='"$(abspath tests/fake-libc.prx)"' -DAPP_GPU_NOTICES='"$(abspath build/app/NOTICES-GPU.txt)"'

$(HOST_OUT)/install_data.o: coreorbis/orbis-shims/install_data.cpp coreorbis/orbis-shims/ProsperoInstall.h \
		$(HOST_OUT)/fake-eboot.bin.z tests/fake-libc.prx app/sce_sys/param.json app/sce_sys/icon0.png \
		$(HOST_OUT)/pic0.dds.z build/app/NOTICES-GPU.txt $(DEFS_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(DEFS) $(INCS) $(PORT_WARN) $(HOST_APP_DEFS) -c -o $@ $<

$(HOST_OUT)/helper_data.o: coreorbis/orbis-shims/helper_data.cpp coreorbis/orbis-shims/ProsperoJailbreak.h $(HOST_OUT)/fbneo-ps5-helper $(DEFS_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(DEFS) $(INCS) $(PORT_WARN) -DHELPER_ELF='"$(abspath $(HOST_OUT)/fbneo-ps5-helper)"' -c -o $@ $<

$(HOST_OUT)/fbneo-ps5-helper: $(HOST_HELPER_OBJ)
	$(HOST_CXX) $(HOST_SAN) -o $@ $^ -lpthread

$(HOST_OUT)/fbneo-ps5-installer: $(HOST_INSTALLER_OBJ) $(HOST_OUT)/install_data.o
	$(HOST_CXX) $(HOST_SAN) -o $@ $^ -lpthread

$(HOST_OUT)/fbneo-ps5-host: $(HOST_EMU_OBJ) $(HOST_LIBSMB2_OBJ) $(HOST_LIBNFS_OBJ) $(HOST_LIB7Z_OBJ) $(HOST_OUT)/helper_data.o \
		$(HOST_CORE_OUT)/libfbneo.a | $(HOST_OUT)/lib7z/names.ok
	$(HOST_CXX) $(HOST_SAN) -o $@ $^ $(NETFS_WRAP_GCC) -lpthread -lm $(GPU_HOST_LIBS)

# FBNeo's own DAT writer (src/burner/dat.cpp, and misc.cpp for each set's "Bootleg, Hack..." comment), unchanged, with
# what FBNeo's frontend headers give them (host/fbneo_dat.h) and host/fbneo_dat.cpp: `fbneo_headless dat`
HOST_DAT_OBJ := $(HOST_OUT)/dat/fbneo/src/burner/dat.o $(HOST_OUT)/dat/fbneo/src/burner/misc.o $(HOST_OUT)/dat/host/fbneo_dat.o
HOST_DAT_FLAGS = -O1 -g1 $(HOST_CORE_SAN) $(CORE_CXXFLAGS) $(DEFS) $(CORE_DEFS) $(CORE_INCS) -I$(ROOT)/src/intf \
	-I$(ROOT)/src/intf/input -include host/fbneo_dat.h
$(HOST_OUT)/dat/fbneo/%.o: $(ROOT)/%.cpp host/fbneo_dat.h $(DEFS_STAMP) | $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_DAT_FLAGS) -c -o $@ $<
$(HOST_OUT)/dat/host/%.o: host/%.cpp host/fbneo_dat.h $(DEFS_STAMP) | $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_DAT_FLAGS) -c -o $@ $<

# the core and the glue alone (tests: ROM sets, states, DIP switches; .7z sets with the same reader; the ROM DAT)
$(HOST_OUT)/fbneo_headless: $(HOST_OUT)/glue/host/fbneo_headless.o $(HOST_OUT)/glue/frontend/fe_burn.o \
		$(HOST_OUT)/glue/core/burn_frontend.o $(HOST_OUT)/port/frontend/third_party/unzip.o \
		$(HOST_OUT)/port/frontend/third_party/ioapi.o $(HOST_OUT)/port/frontend/fe_7z.o $(HOST_OUT)/port/frontend/fe_hdd.o \
		$(HOST_LIB7Z_OBJ) $(HOST_DAT_OBJ) $(HOST_CORE_OUT)/libfbneo.a
	$(HOST_CXX) $(HOST_SAN) -o $@ $^ -lm -lpthread

# netfs's own test: the netfs code, the stub backends and an in-memory share, linked with the same --wrap list
HOST_NETFS_TEST_OBJ := $(patsubst %.cpp,$(HOST_OUT)/port/%.o,$(NETFS_CORE_SRC) netfs/backend_smb_stub.cpp netfs/backend_nfs_stub.cpp \
	tests/test_netfs.cpp)
# minizip and a whole static zlib (FBNeo's, as the app has it) go into it too: the test opens a .zip and a .gz on the
# fake share, through the --wrap list
HOST_ZLIB_OBJ := $(patsubst %.c,$(HOST_OUT)/zlib/%.o,$(notdir $(ZLIB_SRC)) gzclose.c gzlib.c gzread.c gzwrite.c)
$(HOST_OUT)/zlib/%.o: $(ROOT)/src/dep/libs/zlib/%.c
	@mkdir -p $(dir $@)
	$(HOST_CC) $(HOST_OPT) -DHAVE_UNISTD_H -I$(ROOT)/src/dep/libs/zlib -w -c -o $@ $<
%/port/tests/test_netfs.o: EXTRA_FLAGS = -Inetfs -Ifrontend/third_party
HOST_NETFS_TEST_EXTRA := $(HOST_OUT)/port/frontend/third_party/unzip.o $(HOST_OUT)/port/frontend/third_party/ioapi.o
$(HOST_OUT)/test-netfs: $(HOST_NETFS_TEST_OBJ) $(HOST_NETFS_TEST_EXTRA) $(HOST_ZLIB_OBJ) tests/netfs_fake.h
	$(HOST_CXX) $(HOST_SAN) -o $@ $(HOST_NETFS_TEST_OBJ) $(HOST_NETFS_TEST_EXTRA) $(HOST_ZLIB_OBJ) $(NETFS_WRAP_GCC) -lpthread

test: host $(HOST_OUT)/test-netfs
	bash tests/run-tests.sh
	python3 tests/test_netplay_frontend.py

# the ROM DAT (ps5/dat/, and on each release): every set of the drivers built in, as FBNeo writes its DATs. Made again
# after a core update or a version change (the tests fail while the committed one differs).
DAT := dat/fbneo-ps5-arcade.dat
dat: $(HOST_OUT)/fbneo_headless
	@mkdir -p $(dir $(DAT))
	sh tools/make_dat.sh $< $(DAT)

# NFS backend unit test: backend_nfs.cpp against an in-memory libnfs (tests/libnfs_mock.cpp), no network
NFS_TEST := $(HOST_OUT)/nfs-backend-test
$(NFS_TEST): tests/nfs_backend_test.cpp tests/libnfs_mock.cpp tests/libnfs_mock.h netfs/backend_nfs.cpp netfs/backend_nfs.h netfs/netfs_backend.h
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(PORT_WARN) $(LIBNFS_FLAGS) -Inetfs -Itests -o $@ \
		tests/nfs_backend_test.cpp tests/libnfs_mock.cpp netfs/backend_nfs.cpp -lpthread

# the same backend on real libnfs (the objects of the host build), against loopback sockets that misbehave
NFS_LOOP_TEST := $(HOST_OUT)/nfs-loopback-test
$(NFS_LOOP_TEST): tests/nfs_loopback_test.cpp netfs/backend_nfs.cpp netfs/backend_nfs.h netfs/netfs_backend.h $(HOST_LIBNFS_OBJ)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(PORT_WARN) $(LIBNFS_FLAGS) -Inetfs -o $@ \
		tests/nfs_loopback_test.cpp netfs/backend_nfs.cpp $(HOST_LIBNFS_OBJ) -lpthread

# the same backend against a real NFSv3 server (unfs3): not part of `make test`, needs rpcbind and unfsd
NFS_SERVER_TEST := $(HOST_OUT)/nfs-server-test
$(NFS_SERVER_TEST): tests/nfs_server_test.cpp netfs/backend_nfs.cpp netfs/backend_nfs.h netfs/netfs_backend.h $(HOST_LIBNFS_OBJ)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(PORT_WARN) $(LIBNFS_FLAGS) -Inetfs -o $@ \
		tests/nfs_server_test.cpp netfs/backend_nfs.cpp $(HOST_LIBNFS_OBJ) -lpthread

test-nfs-server: $(NFS_SERVER_TEST)
	bash tests/nfs_server_test.sh $(NFS_SERVER_TEST)

test-nfs: $(NFS_TEST) $(NFS_LOOP_TEST)
	ASAN_OPTIONS=detect_leaks=1 $(NFS_TEST)
	ASAN_OPTIONS=detect_leaks=1 $(NFS_LOOP_TEST)

# the shelf's storage tabs (frontend/fe_tabs.h): header only, so no app code is linked
TABS_TEST := $(HOST_OUT)/tabs-test
$(TABS_TEST): tests/test_tabs.cpp frontend/fe_tabs.h frontend/fe_games.h
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(PORT_WARN) -Ifrontend -o $@ tests/test_tabs.cpp

test-tabs: $(TABS_TEST)
	$(TABS_TEST)

test: test-nfs test-tabs

# 2.3: the CRT shaders' thread pool with a thread limit (the picture thread's 4 of the console's 6): the same picture,
# and For() waits only for the workers it uses (tests/test_crt_pool.cpp)
CRT_POOL_TEST := $(HOST_OUT)/test-crt-pool
$(CRT_POOL_TEST): tests/test_crt_pool.cpp coreorbis/orbis-shims/ProsperoCrt.cpp coreorbis/orbis-shims/ProsperoCrt.h \
		coreorbis/orbis-shims/ProsperoThread.h
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(PORT_WARN) -Icoreorbis/orbis-shims -o $@ tests/test_crt_pool.cpp \
		coreorbis/orbis-shims/ProsperoCrt.cpp -lpthread

test-crt-pool: $(CRT_POOL_TEST)
	$(CRT_POOL_TEST)

test: test-crt-pool

# 2.3: the frame pacing's decisions (frontend/fe_pacing.h, header only): when a frame goes undrawn
PACING_TEST := $(HOST_OUT)/test-pacing
$(PACING_TEST): tests/test_pacing.cpp frontend/fe_pacing.h
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(PORT_WARN) -Ifrontend -o $@ tests/test_pacing.cpp

test-pacing: $(PACING_TEST)
	$(PACING_TEST)

test: test-pacing

# 2.0: the 7z reader (fe_7z.cpp on FBNeo's lib7z) on the archives in tests/7z/ (tests/make_7z_fixtures.py made them)
SEVENZIP_TEST := $(HOST_OUT)/test-7z
$(SEVENZIP_TEST): tests/test_7z.cpp $(HOST_OUT)/port/frontend/fe_7z.o $(HOST_LIB7Z_OBJ) $(HOST_ZLIB_OBJ)
	$(HOST_CXX) -std=c++17 $(HOST_OPT) $(HOST_SAN) $(PORT_WARN) -Ifrontend -isystem $(ROOT)/src/dep/libs/zlib -o $@ tests/test_7z.cpp \
		$(HOST_OUT)/port/frontend/fe_7z.o $(HOST_LIB7Z_OBJ) $(HOST_ZLIB_OBJ) -lpthread

test-7z: $(SEVENZIP_TEST)
	ASAN_OPTIONS=detect_leaks=1 $(SEVENZIP_TEST) tests/7z

test: test-7z

# 2.6 (fbneo-ps5#8): the borders' unit tests, ported from Genesis Plus GX PS5 2.1's (themselves from Snes9x PS5 2.7's).
# The border pack (fe_border.cpp, fe_borderimg.cpp, fe_borderfetch.cpp) with the renderer and the systems' table stood in for
# by the test: generated PNGs through the lookup order (the set's own, its parent's, the defaults), the window, the backdrop,
# the rim, the shape, the index of The Bezel Project's names and the downloads
BORDER_TEST := $(HOST_OUT)/test-border-pack
BORDER_TEST_OBJ := $(patsubst %.cpp,$(HOST_OUT)/port/%.o,tests/test_border_pack.cpp frontend/fe_border.cpp frontend/fe_borderimg.cpp \
	frontend/fe_borderfetch.cpp frontend/fe_coverfetch.cpp frontend/fe_settings.cpp coreorbis/orbis-shims/orbis_paths.cpp)
$(BORDER_TEST): $(BORDER_TEST_OBJ) $(HOST_ZLIB_OBJ)
	$(HOST_CXX) $(HOST_SAN) -o $@ $^ -lpthread
# the border in the renderer (ProsperoVideo.cpp) on the CPU and for the GPU (its front, ProsperoGpu.cpp, stood in for), against
# the host's video output
BORDER_RENDER_TEST := $(HOST_OUT)/test-border-render
BORDER_RENDER_OBJ := $(patsubst %.cpp,$(HOST_OUT)/port/%.o,tests/test_border_render.cpp coreorbis/orbis-shims/ProsperoVideo.cpp \
	coreorbis/orbis-shims/ProsperoCrt.cpp coreorbis/orbis-shims/ProsperoCrash.cpp coreorbis/orbis-shims/orbis_paths.cpp host/sce_host.cpp)
$(BORDER_RENDER_TEST): $(BORDER_RENDER_OBJ)
	$(HOST_CXX) $(HOST_SAN) -o $@ $^ -lpthread
# the helper's download loop with its covers and borders lanes (fe_coverworker.cpp), against a fake HTTP client
DOWNLOAD_WORKER_TEST := $(HOST_OUT)/test-download-worker
DOWNLOAD_WORKER_OBJ := $(patsubst %.cpp,$(HOST_OUT)/port/%.o,tests/test_download_worker.cpp frontend/fe_coverworker.cpp frontend/fe_coverfetch.cpp \
	frontend/fe_http.cpp coreorbis/orbis-shims/orbis_paths.cpp coreorbis/orbis-shims/ProsperoCrash.cpp host/sce_host.cpp)
$(DOWNLOAD_WORKER_TEST): $(DOWNLOAD_WORKER_OBJ)
	$(HOST_CXX) $(HOST_SAN) -o $@ $^ -lpthread

# all three run, a failure in one does not hide the others' results
test-borders: $(BORDER_TEST) $(BORDER_RENDER_TEST) $(DOWNLOAD_WORKER_TEST)
	@status=0; for t in $^; do echo "== $$t"; ASAN_OPTIONS=detect_leaks=1 $$t || status=1; done; exit $$status

test: test-borders
.PHONY: test-borders

# 2.2: the MIPS III core of Killer Instinct (src/cpu/mips3, upstream's new one) on its own, built four ways: the cached
# interpreter or not, the idle-loop skip or not. Known-answer programs, and random programs whose results must be the
# same in all four builds (tests/test_mips3.cpp, tests/run_mips3.sh).
MIPS3_TEST_SRC := $(ROOT)/src/cpu/mips3/mips3.cpp $(ROOT)/src/cpu/mips3_intf.cpp tests/test_mips3.cpp
MIPS3_TESTS := $(foreach c,1 0,$(foreach i,1 0,$(HOST_OUT)/mips3-test-c$(c)i$(i)))
define MIPS3_TEST_RULE
$(HOST_OUT)/mips3-test-c$(1)i$(2): $(MIPS3_TEST_SRC) $(ROOT)/src/cpu/mips3/mips3.h $(ROOT)/src/cpu/mips3_intf.h | $(GEN_STAMP)
	@mkdir -p $$(dir $$@)
	$(HOST_CXX) -O1 -g1 $(HOST_CORE_SAN) $(CORE_CXXFLAGS) $(CORE_DEFS) $(CORE_INCS) -DMIPS3_CACHED_INTERPRETER=$(1) \
		-DMIPS3_IDLE_SKIP=$(2) -o $$@ $(MIPS3_TEST_SRC)
endef
$(foreach c,1 0,$(foreach i,1 0,$(eval $(call MIPS3_TEST_RULE,$(c),$(i)))))

test-mips3: $(MIPS3_TESTS)
	sh tests/run_mips3.sh $(HOST_OUT)

# 2.2: Killer Instinct's hard disk without the game: the core's burn_hdd.cpp and IDE controller with the port's lookup
# and glue, on images tests/make_chd.py makes (tests/test_kinst_hdd.cpp)
KINST_HDD_TEST := $(HOST_OUT)/test-kinst-hdd
# (the test replaces operator new to make one allocation fail: its operator delete frees with free())
$(HOST_OUT)/glue/tests/test_kinst_hdd.o: tests/test_kinst_hdd.cpp frontend/fe_burn.h frontend/fe_hdd.h | $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=gnu++17 $(HOST_OPT) $(HOST_SAN) $(DEFS) $(CORE_DEFS) $(GLUE_INCS) $(GLUE_WARN) -Wno-mismatched-new-delete \
		-fsigned-char -c -o $@ $<
$(KINST_HDD_TEST): $(HOST_OUT)/glue/tests/test_kinst_hdd.o $(HOST_OUT)/glue/frontend/fe_burn.o \
		$(HOST_OUT)/glue/core/burn_frontend.o $(HOST_OUT)/port/frontend/third_party/unzip.o \
		$(HOST_OUT)/port/frontend/third_party/ioapi.o $(HOST_OUT)/port/frontend/fe_7z.o $(HOST_OUT)/port/frontend/fe_hdd.o \
		$(HOST_LIB7Z_OBJ) $(HOST_CORE_OUT)/libfbneo.a
	$(HOST_CXX) $(HOST_SAN) -o $@ $^ -lm -lpthread

test-kinst-hdd: $(KINST_HDD_TEST)
	sh tests/run_kinst_hdd.sh $(KINST_HDD_TEST) $(HOST_OUT)/kinst-hdd

test: test-mips3 test-kinst-hdd

# 2.3: Sega Model 2's i960KB and MB86234 cores (src/cpu/i960, src/cpu/mb86233) on their own, against MAME's own
# i960.cpp and mb86233.cpp (tests/mame_ref, unmodified, on a stand-in emu.h): known answers and random programs that must
# end the same on both (tests/test_cpus.cpp). The port's cores are built as the core is (with UBSan here too); MAME's
# need C++20, and -fwrapv: their signed arithmetic overflows (muli, addi...), which the port's do on unsigned values.
CPUS_PORT_SRC := $(ROOT)/src/cpu/i960/i960.cpp $(ROOT)/src/cpu/i960_intf.cpp $(ROOT)/src/cpu/mb86233/mb86233.cpp \
	$(ROOT)/src/cpu/mb86233_intf.cpp
CPUS_PORT_DEPS := $(ROOT)/src/cpu/i960/i960.h $(ROOT)/src/cpu/i960/i960_ops.inc $(ROOT)/src/cpu/i960_intf.h \
	$(ROOT)/src/cpu/mb86233/mb86233.h $(ROOT)/src/cpu/mb86233/mb86233_ops.inc $(ROOT)/src/cpu/mb86233_intf.h
CPUS_REF_SRC := tests/mame_ref/ref_i960.cpp tests/mame_ref/ref_mb86233.cpp
CPUS_TEST := $(HOST_OUT)/test-cpus
CPUS_TEST_FLAGS = -O1 -g1 $(HOST_CORE_SAN) -fsanitize=undefined -fno-sanitize-recover=undefined $(CORE_DEFS) $(CORE_INCS) \
	-fno-strict-aliasing -fsigned-char
$(HOST_OUT)/cpus/port/%.o: $(ROOT)/src/cpu/%.cpp $(CPUS_PORT_DEPS) | $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(CPUS_TEST_FLAGS) $(CORE_CXXFLAGS) -c -o $@ $<
$(HOST_OUT)/cpus/ref/%.o: tests/mame_ref/%.cpp tests/mame_ref/emu.h tests/mame_ref/i960.cpp tests/mame_ref/i960.h \
		tests/mame_ref/mb86233.cpp tests/mame_ref/mb86233.h
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=c++20 -O1 -g1 $(HOST_CORE_SAN) -fwrapv -fno-strict-aliasing -Itests/mame_ref -w -c -o $@ $<
$(HOST_OUT)/cpus/test_cpus.o: tests/test_cpus.cpp $(CPUS_PORT_DEPS) tests/mame_ref/emu.h tests/mame_ref/i960.h \
		tests/mame_ref/mb86233.h | $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -std=gnu++20 $(CPUS_TEST_FLAGS) -Wno-write-strings -c -o $@ $<
CPUS_TEST_OBJ := $(patsubst $(ROOT)/src/cpu/%.cpp,$(HOST_OUT)/cpus/port/%.o,$(CPUS_PORT_SRC)) \
	$(patsubst tests/mame_ref/%.cpp,$(HOST_OUT)/cpus/ref/%.o,$(CPUS_REF_SRC)) $(HOST_OUT)/cpus/test_cpus.o
$(CPUS_TEST): $(CPUS_TEST_OBJ)
	$(HOST_CXX) $(HOST_CORE_SAN) -fsanitize=undefined -o $@ $^ -lm

test-cpus: $(CPUS_TEST)
	ASAN_OPTIONS=detect_leaks=1 $(CPUS_TEST)

test: test-cpus

# 2.3: Model 2's renderer on its own: MAME's rasterizer (model2_v.cpp, model2rd.ipp) and the port's poly manager on
# synthetic polygons, drawn in one part, by bands, by bands on threads (tests/test_model2_video.cpp)
M2VIDEO_TEST := $(HOST_OUT)/test-model2-video
M2VIDEO_SRC := $(ROOT)/src/burn/drv/sega/model2_v.cpp $(ROOT)/src/burn/drv/sega/model2_vport.cpp $(ROOT)/src/burn/burn_parallel.cpp \
	tests/test_model2_video.cpp
$(M2VIDEO_TEST): $(M2VIDEO_SRC) $(MODEL2_HDRS) | $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(HOST_CXX) -O1 -g1 $(HOST_CORE_SAN) -fsanitize=undefined -fno-sanitize-recover=undefined $(CORE_CXXFLAGS) $(CORE_DEFS) \
		$(CORE_INCS) -o $@ $(M2VIDEO_SRC) -lpthread

test-model2-video: $(M2VIDEO_TEST)
	ASAN_OPTIONS=detect_leaks=1 $(M2VIDEO_TEST)

test: test-model2-video

clean:
	rm -rf build

# the SMB backend against a real Samba (adds `smb-test`, run before the other tests; skipped without smbd)
include tests/smb/smb.mk

.PHONY: ps5 core-ps5 core-host host headless dat test test-nfs test-nfs-server test-tabs test-crt-pool test-pacing test-7z test-mips3 test-kinst-hdd test-cpus test-model2-video send app dist clean
.SECONDARY:

.PHONY: test-netplay
$(HOST_OUT)/test_netplay: tests/test_netplay.cpp frontend/fe_netplay.cpp frontend/fe_netplay.h
	@mkdir -p $(@D)
	$(HOST_CXX) -std=c++17 -O1 -g $(HOST_SAN) -Wall -Wextra -Werror -Ifrontend tests/test_netplay.cpp frontend/fe_netplay.cpp -o $@
test-netplay: $(HOST_OUT)/test_netplay
	ASAN_OPTIONS=detect_leaks=1 $<

.PHONY: test-netplay-frontend
test-netplay-frontend: build/host/fbneo-ps5-host build/host/fbneo_headless
	python3 tests/test_netplay_frontend.py

# Safety regressions: allocation failures, concurrent file growth and malformed update/configuration data.
AUDIT_TEST_FLAGS := -std=c++17 -O1 -g $(HOST_SAN) -fno-omit-frame-pointer $(PORT_WARN) $(INCS)
$(HOST_OUT)/test-pool-failures: tests/test_pool_failures.cpp frontend/fe_pool.h coreorbis/orbis-shims/ProsperoCrt.cpp coreorbis/orbis-shims/ProsperoThread.h
	@mkdir -p $(@D)
	$(HOST_CXX) $(AUDIT_TEST_FLAGS) $< -Wl,--wrap=_Znwm -lpthread -o $@
$(HOST_OUT)/test-update-safety: tests/test_update_safety.cpp coreorbis/orbis-shims/ProsperoInstall.cpp coreorbis/orbis-shims/ProsperoUpdate.cpp
	@mkdir -p $(@D)
	$(HOST_CXX) $(AUDIT_TEST_FLAGS) -ffunction-sections -fdata-sections $< coreorbis/orbis-shims/ProsperoUpdate.cpp -Wl,--gc-sections,--wrap=fread -lpthread -o $@
$(HOST_OUT)/test-config-io: tests/test_config_io.cpp netfs/netfs_core.cpp
	@mkdir -p $(@D)
	$(HOST_CXX) $(AUDIT_TEST_FLAGS) -ffunction-sections -fdata-sections $< -Wl,--gc-sections,--wrap=fopen,--wrap=fsync -lpthread -o $@
$(HOST_OUT)/test-audio-push: tests/test_audio_push.cpp coreorbis/orbis-shims/ProsperoAudio.cpp
	@mkdir -p $(@D)
	$(HOST_CXX) $(AUDIT_TEST_FLAGS) -finstrument-functions -fno-inline -ffunction-sections -fdata-sections $< -Wl,--gc-sections -lpthread -o $@
$(HOST_OUT)/test-image-resize: tests/test_image_resize.cpp frontend/third_party/stb_image_resize2.h
	@mkdir -p $(@D)
	$(HOST_CXX) -std=c++17 -O1 -g -mavx2 $(HOST_SAN) -fno-sanitize-recover=undefined $< -o $@
.PHONY: test-audit
test-audit: $(HOST_OUT)/test-pool-failures $(HOST_OUT)/test-update-safety $(HOST_OUT)/test-config-io $(HOST_OUT)/test-audio-push $(HOST_OUT)/test-image-resize
	@set -e; for n in 1 2 3 4 5 6 7 8; do ASAN_OPTIONS=detect_leaks=1 timeout 10 $(HOST_OUT)/test-pool-failures $$n; done
	@set -e; for n in 2 3 4 5 6 7 8 9; do ASAN_OPTIONS=detect_leaks=0 timeout 10 $(HOST_OUT)/test-pool-failures $$n --crt; done
	ASAN_OPTIONS=detect_leaks=1 $(HOST_OUT)/test-update-safety
	ASAN_OPTIONS=detect_leaks=1 $(HOST_OUT)/test-update-safety --growth
	ASAN_OPTIONS=detect_leaks=1 $(HOST_OUT)/test-config-io
	ASAN_OPTIONS=detect_leaks=1 $(HOST_OUT)/test-audio-push
	ASAN_OPTIONS=detect_leaks=1 $(HOST_OUT)/test-image-resize
	python3 tests/test_build_identity.py

test: test-netplay test-audit

include gpu.mk
