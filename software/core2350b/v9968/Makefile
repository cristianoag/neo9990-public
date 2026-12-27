# NEO9990 V9968 firmware for the Waveshare Core2350B.
#
#   make            build the external cartridge image (ports 88h-8Fh) and copy the UF2 to
#                   <repo>/firmware/neo9990-v9968-io88-<version>.uf2
#   make IO=98      build the V9968-in-place-of-the-host-VDP image (ports 98h-9Fh):
#                   neo9990-v9968-io98-<version>.uf2. Not built by default: the host's own
#                   VDP must be disabled or absent, or both chips drive the bus.
#   make clean      remove the build directories (the firmware/ folder is kept)
#   make SPEC=old   boot with the earlier V9968 register map (no R#20/R#21 lock, R#20 =
#                   [S16][EVR][ECOM]...): neo9990-v9968-io88-oldspec-<version>.uf2. The
#                   default is the current map; the console command "spec old" switches
#                   a running image until the next power cycle.
#   make VERSION=v1.02
#
# Needs the Raspberry Pi Pico SDK, an Arm GNU toolchain, CMake and (optionally)
# Ninja. They are looked up in ~/.pico-sdk (the layout the VS Code Pico extension
# installs); override PICO_SDK_PATH, PICO_TOOLCHAIN_PATH, CMAKE, NINJA or
# PICOTOOL_DIR to use other copies.

CHIP    := v9968
VERSION ?= v1.02
IO      ?= 88
SPEC    ?= new

ifneq ($(filter-out 88 98,$(IO)),)
$(error IO must be 88 or 98)
endif
ifneq ($(filter-out new old,$(SPEC)),)
$(error SPEC must be new or old)
endif
UF2_TAG := -io$(IO)$(if $(filter old,$(SPEC)),-oldspec)

HOME_DIR       := $(subst \,/,$(or $(USERPROFILE),$(HOME)))
PICO_HOME      ?= $(HOME_DIR)/.pico-sdk
PICO_SDK_VERSION ?= 2.3.1
PICO_SDK_PATH  ?= $(PICO_HOME)/sdk/$(PICO_SDK_VERSION)
PICO_TOOLCHAIN_PATH ?= $(lastword $(sort $(wildcard $(PICO_HOME)/toolchain/*)))
PICOTOOL_DIR   ?= $(PICO_HOME)/picotool/$(PICO_SDK_VERSION)/picotool
CMAKE          ?= $(or $(lastword $(sort $(wildcard $(PICO_HOME)/cmake/*/bin/cmake.exe $(PICO_HOME)/cmake/*/bin/cmake))),cmake)
NINJA          ?= $(lastword $(sort $(wildcard $(PICO_HOME)/ninja/*/ninja.exe $(PICO_HOME)/ninja/*/ninja)))

BUILD_ROOT := build
BUILD_DIR := $(BUILD_ROOT)/io$(IO)$(if $(filter old,$(SPEC)),-oldspec)
OUT_DIR   := ../../../firmware
UF2       := neo9990-$(CHIP)$(UF2_TAG)-$(VERSION).uf2

CMAKE_ARGS := -S . -B $(BUILD_DIR) \
	-DPICO_SDK_PATH="$(PICO_SDK_PATH)" \
	-DNEO_FW_VERSION="$(VERSION)" \
	-DNEO_V9968_IO="$(IO)" \
	-DNEO_V9968_SPEC="$(SPEC)"
ifneq ($(PICO_TOOLCHAIN_PATH),)
CMAKE_ARGS += -DPICO_TOOLCHAIN_PATH="$(PICO_TOOLCHAIN_PATH)"
endif
ifneq ($(wildcard $(PICOTOOL_DIR)),)
CMAKE_ARGS += -Dpicotool_DIR="$(PICOTOOL_DIR)"
endif
ifneq ($(NINJA),)
CMAKE_ARGS += -G Ninja -DCMAKE_MAKE_PROGRAM="$(NINJA)"
endif

.PHONY: all configure build clean

all: build
	"$(CMAKE)" -E make_directory $(OUT_DIR)
	"$(CMAKE)" -E copy $(BUILD_DIR)/neo9990_$(CHIP).uf2 $(OUT_DIR)/$(UF2)
	@echo Built $(OUT_DIR)/$(UF2)

configure:
	"$(CMAKE)" $(CMAKE_ARGS)

build: configure
	"$(CMAKE)" --build $(BUILD_DIR)

clean:
	"$(CMAKE)" -E remove_directory $(BUILD_ROOT)
