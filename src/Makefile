NAME = GapNoise
FILES_DSP = GapNoise.cpp
FILES_UI =
DPF_PATH ?= ../dpf
DPF_TARGET_DIR ?= $(abspath ../bin)
DPF_BUILD_DIR ?= $(abspath ../build)
CXXFLAGS += -fno-fast-math
EXTRA_DSP_DEPENDENCIES = GapDSP.hpp DistrhoPluginInfo.h
include $(DPF_PATH)/Makefile.plugins.mk
all: lv2 vst3
$(BUILD_DIR)/GapNoise.cpp.o: GapDSP.hpp DistrhoPluginInfo.h
