# GENRA HIRN: the AI next to GENRA CHOP (a test plugin of its own, in a folder of the GENRA Test repo). Build:
#   make RACK_DIR=/path/to/Rack-SDK dist
# Self-contained: GENRA CHOP's style list is copied into src/Styles.hpp.
RACK_DIR ?= ../..

SOURCES += $(wildcard src/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

include $(RACK_DIR)/plugin.mk
