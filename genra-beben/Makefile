# GENRA BEBEN VCV: the bass synth BEBEN (a test plugin of its own, in a folder of the GENRA Test repo). Build:
#   make genra-src && make RACK_DIR=/path/to/Rack-SDK dist
RACK_DIR ?= ../..

SOURCES += $(wildcard src/*.cpp) $(wildcard src/*/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

ifeq ($(filter genra-src,$(MAKECMDGOALS)),)
include $(RACK_DIR)/arch.mk
endif

# The shared parts of the GENRA family (knobs, Follow GENRA CHOP / TECHNO, the link hub, MONO's filters, SCHMELZ's
# reverb) and GRUND's basses come fresh from Genra-for-Vcv (branch umbau) before every build. The link hub must be the
# same as GENRA CHOP's and GENRA TECHNO's, or Follow does not find them.
GENRA_REPO ?= https://github.com/Camillowup/Genra-for-Vcv
GENRA_BRANCH ?= umbau
genra-src:
	rm -rf .genra-repo genra res/knob
	git clone -q --depth 1 -b $(GENRA_BRANCH) $(GENRA_REPO) .genra-repo
	cp -r .genra-repo/shared/src genra
	mkdir -p genra/grund && cp .genra-repo/instruments/src/grund/GrundDsp.hpp .genra-repo/instruments/src/grund/GrundPresets.hpp genra/grund/
	sed -i.bak 's|\.\./\.\./\.\./shared/src/|../|g' genra/grund/GrundDsp.hpp genra/grund/GrundPresets.hpp && rm -f genra/grund/*.bak
	mkdir -p res && cp -r .genra-repo/techno/res/knob res/knob
	rm -rf .genra-repo
ifeq ($(filter genra-src clean,$(MAKECMDGOALS)),)
ifeq ($(wildcard genra/Follow.hpp),)
$(error GENRA's shared parts are missing: run "make genra-src" first)
endif
endif

# std::thread / std::mutex (the link hub)
ifndef ARCH_WIN
	LDFLAGS += -lpthread
endif

ifeq ($(filter genra-src,$(MAKECMDGOALS)),)
include $(RACK_DIR)/plugin.mk
endif
