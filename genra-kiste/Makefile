# GENRA KISTE: the crate digger KISTE (a test plugin of its own, in a folder of the GENRA Test repo). Build:
#   make genra-src && make RACK_DIR=/path/to/Rack-SDK dist
RACK_DIR ?= ../..

SOURCES += $(wildcard src/*.cpp) $(wildcard src/*/*.cpp)
# dr_libs (decoders) and Signalsmith Stretch (STRETCH), both in dep/ (licenses/NOTICE.md)
FLAGS += -Idep
# demucs.cpp (the stems, dep/demucs, MIT) needs C++17 and Eigen (header-only, MPL-2.0; MSYS2: mingw-w64-x86_64-eigen3)
SOURCES += $(wildcard dep/demucs/*.cpp)
EIGEN_DIR ?= /mingw64/include/eigen3

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)
DISTRIBUTABLES += licenses

include $(RACK_DIR)/arch.mk

# std::thread (the worker, the folder scan)
ifndef ARCH_WIN
	LDFLAGS += -lpthread
endif

# The GENRA family's shared parts (knobs, Follow GENRA, the link hub, the look) come fresh before every build: from
# Genra-for-Vcv, branch umbau (shared/src, the same as GENRA CHOP and GENRA TECHNO, so Follow GENRA reaches them)
GENRA_REPO ?= https://github.com/Camillowup/Genra-for-Vcv
GENRA_BRANCH ?= umbau
genra-src:
	rm -rf .genra-repo genra res/knob
	git clone -q --depth 1 -b $(GENRA_BRANCH) $(GENRA_REPO) .genra-repo
	cp -r .genra-repo/shared/src genra
	mkdir -p res && cp -r .genra-repo/res/knob res/knob
	rm -rf .genra-repo
ifeq ($(filter genra-src clean,$(MAKECMDGOALS)),)
ifeq ($(wildcard genra/Follow.hpp),)
$(error GENRA's shared parts are missing: run "make genra-src" first)
endif
endif

include $(RACK_DIR)/plugin.mk

# only these files see Eigen and C++17 (the module itself stays C++11)
DEMUCS_FLAGS := -std=c++17 -I$(EIGEN_DIR) -Wno-unused-variable -Wno-sign-compare -Wno-unused-but-set-variable -Wno-deprecated-declarations
build/dep/demucs/%.cpp.o: CXXFLAGS += $(DEMUCS_FLAGS)
build/src/kiste/KisteStems.cpp.o: CXXFLAGS += $(DEMUCS_FLAGS)
