DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
CXX := $(DEVKITARM)/bin/arm-none-eabi-g++
OBJCOPY := $(DEVKITARM)/bin/arm-none-eabi-objcopy
GBAFIX := $(DEVKITPRO)/tools/bin/gbafix
TONC := $(DEVKITPRO)/libtonc
ARCH := -mcpu=arm7tdmi -mthumb -mthumb-interwork
CXXFLAGS := $(ARCH) -O2 -g -std=c++17 -Wall -Wextra -Wshadow -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections -MMD -MP
CPPFLAGS := -Iinclude -isystem $(TONC)/include
OBJECTS := $(patsubst src/%.cpp,build/%.o,$(wildcard src/*.cpp)) build/audio_assets.o

.PHONY: all clean test
all: Nano3D.gba
build:
	mkdir -p $@
build/%.o: src/%.cpp Makefile | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@
build/audio_assets.o: src/audio_assets.S $(wildcard assets/audio/*.pcm) Makefile | build
	$(CXX) $(ARCH) -c $< -o $@
build/Nano3D.elf: $(OBJECTS)
	$(CXX) $(ARCH) -specs=gba.specs -Wl,-Map,build/Nano3D.map $^ -L$(TONC)/lib -ltonc -o $@
Nano3D.gba: build/Nano3D.elf
	$(OBJCOPY) -O binary $< $@
	$(GBAFIX) $@ -tNANO3D -cN3DE -m00
test: Nano3D.gba
	python3 tools/smoke.py
clean:
	rm -rf build Nano3D.gba
-include $(OBJECTS:.o=.d)

# Hot raster and projection loops use ARM code in IWRAM.
build/bitmap.o build/render.o: CXXFLAGS += -marm
