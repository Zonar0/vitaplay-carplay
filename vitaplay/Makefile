# VitaPlay - builds VitaPlay.vpk with the VitaSDK toolchain (no CMake needed).
#   make              build the VPK, screens in English
#   make LANGUE=fr    the same app with its screens in French
#   make assets     regenerate LiveArea images (needs Java)

TITLE_ID := VPLY00001
TARGET   := VitaPlay
VERSION  := 00.10

VITASDK  ?= $(HOME)/vitasdk
PREFIX   := $(VITASDK)/bin/arm-vita-eabi
CC       := $(PREFIX)-gcc

# Language of the screens (src/langue.h). Each has its own build folder.
LANGUE ?= en
B    := $(if $(filter en,$(LANGUE)),build-en,build-fr)
SRC  := $(wildcard src/*.c)
OBJ  := $(patsubst src/%.c,$(B)/%.o,$(SRC))

# Kernel byte-pump plugin for the on-device Bluetooth iAP2 bootstrap (src/btboot.c drives it).
BTPLUGIN     := btplugin/vitaplaybt.skprx
# Weak stub: VitaPlay must load even when the plugin is not resident (it is loaded at boot via
# taiHEN config.txt, not by this app), so the vpbt_* imports degrade to safe no-ops.
BTPLUGIN_STUB := btplugin/stubs/libvitaplaybt_stub_weak.a
# SoftAP bring-up plugin for router-free AP mode (src/apmode.c drives it via files).
AP_PLUGIN    := ../vitauap/plugin/vitauap.skprx

# No -g: vita-make-fself copies debug sections, with the paths of your home folder, into eboot.bin.
CFLAGS  := -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
	-Wno-format-truncation
ifeq ($(LANGUE),en)
CFLAGS  += -DANGLAIS
endif
LDFLAGS := -Wl,-q
LIBS := \
	-Lbtplugin/stubs -lvitaplaybt_stub_weak \
	-lvita2d -lfreetype -lpng -ljpeg -lz -lbz2 \
	-lmbedtls -lmbedx509 -lmbedcrypto -lsodium -lopus \
	-lSceDisplay_stub -lSceGxm_stub -lSceSysmodule_stub -lSceCtrl_stub -lSceTouch_stub \
	-lScePgf_stub -lSceCommonDialog_stub -lSceAppMgr_stub -lSceAppUtil_stub \
	-lSceNet_stub -lSceNetPs_stub -lSceNetCtl_stub -lScePower_stub -lSceVideodec_stub -lSceRtc_stub \
	-ltaihen_stub \
	-lSceAudio_stub \
	-lpthread -lm -lc

ASSETS := sce_sys/icon0.png sce_sys/livearea/contents/bg.png \
	sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/template.xml

all: $(TARGET).vpk

$(B)/%.o: src/%.c $(wildcard src/*.h) | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B):
	mkdir -p $(B)

# Build the kernel plugin and its userspace stub (recursive make in btplugin/).
$(BTPLUGIN) $(BTPLUGIN_STUB):
	$(MAKE) -C btplugin

$(AP_PLUGIN):
	$(MAKE) -C ../vitauap/plugin

$(OBJ): | $(BTPLUGIN_STUB)

$(B)/$(TARGET).elf: $(OBJ) $(BTPLUGIN_STUB)
	$(CC) $(LDFLAGS) $(OBJ) $(LIBS) -o $@

# See src/reserve.c for the second try.
$(B)/$(TARGET).velf: $(B)/$(TARGET).elf
	$(VITASDK)/bin/vita-elf-create $< $@ || { \
		$(CC) $(CFLAGS) -DRESERVE=8192 -c src/reserve.c -o $(B)/reserve-pad.o && \
		$(CC) $(LDFLAGS) $(filter-out $(B)/reserve.o,$(OBJ)) $(B)/reserve-pad.o -Wl,-u,vitaplay_reserve $(LIBS) -o $< && \
		$(VITASDK)/bin/vita-elf-create $< $@; }

# No -s: AP mode needs SceNetPs (restricted) and the privileged port 67, i.e. an unsafe self.
$(B)/eboot.bin: $(B)/$(TARGET).velf
	$(VITASDK)/bin/vita-make-fself $< $@

$(B)/param.sfo:
	$(VITASDK)/bin/vita-mksfoex -s TITLE_ID=$(TITLE_ID) -s APP_VER=$(VERSION) "$(TARGET)" $@

$(TARGET).vpk: $(B)/eboot.bin $(B)/param.sfo $(ASSETS) $(BTPLUGIN) $(AP_PLUGIN)
	$(VITASDK)/bin/vita-pack-vpk -s $(B)/param.sfo -b $(B)/eboot.bin \
		$(foreach f,$(ASSETS),-a $(f)=$(f)) \
		-a $(BTPLUGIN)=vitaplaybt.skprx -a $(AP_PLUGIN)=vitauap.skprx $@

assets:
	java tools/GenAssets.java sce_sys

clean:
	rm -rf build-fr build-en $(TARGET).vpk
	$(MAKE) -C btplugin clean

.PHONY: all assets clean
