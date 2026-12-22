# GENRA ERREGER (a test plugin of its own, in a folder of the GENRA Test repo). Build:
#   make genra-src && (engine: see engine/CMakeLists.txt, into res/erreger-engine.dll|so) && make RACK_DIR=/path/to/Rack-SDK dist
RACK_DIR ?= ../..

SOURCES += $(wildcard src/*.cpp)
# GENRA CHOP's look with its dark mode (genra/core/Palette.hpp)
FLAGS += -DGENRA_LOOK=1

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)
DISTRIBUTABLES += licenses

include $(RACK_DIR)/arch.mk
ifndef ARCH_WIN
	LDFLAGS += -lpthread -ldl
endif

# GENRA's shared parts (Follow, the link hub, the look, the knobs) come fresh from the GENRA repo
GENRA_REPO ?= https://github.com/Camillowup/Genra-for-Vcv
GENRA_BRANCH ?= umbau
genra-src:
	rm -rf .genra-repo genra res/knob res/dark/knob
	git clone -q --depth 1 -b $(GENRA_BRANCH) $(GENRA_REPO) .genra-repo
	cp -r .genra-repo/shared/src genra
	mkdir -p res/dark
	cp -r .genra-repo/extras/res/knob res/knob
	cp -r .genra-repo/extras/res/dark/knob res/dark/knob
	rm -rf .genra-repo

include $(RACK_DIR)/plugin.mk
