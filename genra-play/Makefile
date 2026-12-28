# SPDX-License-Identifier: GPL-3.0-only
# GENRA PLAY. Needs: arm-none-eabi-gcc/g++, python3 with pillow, Roboto Condensed Bold, moth-sdk (tools/get-sdk.sh) and
# GENRA CHOP's source (Genra-for-Vcv, branch umbau).
#   make            build/PolyendPlay_GENRA_03.ppf, for the Polyend Play Rev 1 (MK66)
#   make sim        build/sim/genra-play, the same program on a Linux PC
#   make test       the core alone with sanitizers
GENRA ?= ../../genra-for-vcv
LIBPLAY_DIR ?= sdk
all: image
EXTRA_CFLAGS ?= -DHAL_USB_MIDI=0
include $(LIBPLAY_DIR)/libplay/app.mk
CXX := $(CROSS)g++
INC := -Icore -I$(GENRA)/chop/src
HH := Core Motiv Song Styles
CORE := App Panel Draw Store Lib Dsp
CXXF := -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fsingle-precision-constant -ffunction-sections -fdata-sections -fno-common -Wall -Wextra -Wno-format-truncation $(INC)
FONTS := xs s m l xl
TTF ?= /usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-Bold.ttf
NM := $(CROSS)nm

build/fonts/s.eve: ; @mkdir -p $(@D); $(PYTHON) $(LP)/tools/eve_font.py $(TTF) 12 0x00000 $@
build/fonts/xs.eve: ; @mkdir -p $(@D); $(PYTHON) $(LP)/tools/eve_font.py $(TTF) 10 0x30000 $@
build/fonts/m.eve: ; @mkdir -p $(@D); $(PYTHON) $(LP)/tools/eve_font.py $(TTF) 15 0x08000 $@
build/fonts/l.eve: ; @mkdir -p $(@D); $(PYTHON) $(LP)/tools/eve_font.py $(TTF) 20 0x10000 $@
build/fonts/xl.eve: ; @mkdir -p $(@D); $(PYTHON) $(LP)/tools/eve_font.py $(TTF) 44 0x20000 $@ --digits
FSYM = --redefine-sym _binary_$*_eve_start=font_$*_start --redefine-sym _binary_$*_eve_end=font_$*_end --redefine-sym _binary_$*_eve_size=font_$*_size
build/arm/font_%.o: build/fonts/%.eve
	@mkdir -p $(@D); cd build/fonts && $(OBJCOPY) -I binary -O elf32-littlearm -B arm --rename-section .data=.rodata.fonts,alloc,load,readonly,data,contents $(FSYM) $*.eve ../../$@

build/arm/Dsp.o: core/Dsp.cpp core/Dsp.hpp core/Synth.hpp ; @mkdir -p $(@D); $(CXX) $(CPUFLAGS) $(CXXF) -O2 -g -c $< -o $@
build/arm/%.o: core/%.cpp $(wildcard core/*.h*) ; @mkdir -p $(@D); $(CXX) $(CPUFLAGS) $(CXXF) -Os -g -c $< -o $@
build/arm/hh/%.o: $(GENRA)/chop/src/hh/%.cpp ; @mkdir -p $(@D); $(CXX) $(CPUFLAGS) $(CXXF) -Os -g -c $< -o $@
build/arm/play/%.o: play/%.c $(wildcard play/*.h) core/plat.h ; @mkdir -p $(@D); $(CC) $(CFLAGS) -c $< -o $@
DRV := $(filter-out $(LPB)/libplay/src/hal_video.o $(LPB)/libplay/src/newlib_stubs.o,$(LP_BASE_OBJ)) $(call lpobj,libplay/src/hal_audio.c libplay/src/audio_out_core.c libplay/src/fat32.c libplay/src/hal_encoder.c libplay/src/hal_leds.c libplay/src/hal_timer.c libplay/src/hal_display_font.c)
OBJ := build/arm/play/main.o build/arm/play/card.o build/arm/play/eve.o $(CORE:%=build/arm/%.o) $(HH:%=build/arm/hh/%.o) $(FONTS:%=build/arm/font_%.o)
build/genra-play.elf: $(OBJ) $(DRV) play/genra.ld
	$(CXX) $(CPUFLAGS) -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Tplay/genra.ld -Wl,-Map=build/genra-play.map -o $@ $(DRV) $(OBJ) -lm
	@if $(NM) $@ | grep -q "_GLOBAL__sub_I"; then echo "static constructors: libplay's start does not run them"; exit 1; fi
	$(SIZE) -A $@ | grep -v debug
image: build/genra-play.elf
	$(OBJCOPY) -O binary $< build/genra-play.bin
	$(call LP_IMAGE,build/genra-play.bin,genra-play)
	$(PYTHON) tools/ppf.py build/genra-play_p0_0xb1000.ppf build/PolyendPlay_GENRA_03.ppf

ifneq ($(filter sim,$(MAKECMDGOALS)),)
include $(LIBPLAY_DIR)/sim/sim.mk
SIM_APP_CFLAGS := -DSIM_BUILD=1
build/simcore/%.o: core/%.cpp $(wildcard core/*.h*) ; @mkdir -p $(@D); g++ $(CXXF) -O2 -g -c $< -o $@
build/simcore/hh/%.o: $(GENRA)/chop/src/hh/%.cpp ; @mkdir -p $(@D); g++ $(CXXF) -O2 -g -c $< -o $@
build/simcore/font_%.o: build/fonts/%.eve ; @mkdir -p $(@D); cd build/fonts && objcopy -I binary -O elf64-x86-64 -B i386:x86-64 --rename-section .data=.rodata,alloc,load,readonly,data,contents $(FSYM) $*.eve ../../$@
SIMO := $(CORE:%=build/simcore/%.o) $(HH:%=build/simcore/hh/%.o) $(FONTS:%=build/simcore/font_%.o)
$(SIM_O)/app/play/main.o $(SIM_O)/app/play/card.o $(SIM_O)/app/play/eve.o: play/eve.h play/card.h core/plat.h
$(SIM_B)/genra-play: $(SIM_O)/app/play/main.o $(SIM_O)/app/play/card.o $(SIM_O)/app/play/eve.o $(SIMO) $(SIM_BASE_OBJ)
	g++ -pthread $^ $(SIM_LIBS) -o $@
sim: $(SIM_B)/genra-play
endif
test: ; test/run.sh $(GENRA)
clean: ; rm -rf build
.PHONY: all image sim test clean
