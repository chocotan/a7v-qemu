PROJECT := $(abspath ../..)
BUILD := $(PROJECT)/runtime/research/display-build
ROOT := $(PROJECT)/runtime/prepared/root
LIBDIR := $(ROOT)/lib/aarch64-linux-gnu
CLANG ?= clang
COMMON := --target=aarch64-linux-gnu -fuse-ld=lld -nostdlib -mno-outline-atomics -std=c11 -O2 -g -Wall -Wextra -Werror -fPIC -pthread -isystem /usr/aarch64-linux-gnu/include
ORIGINAL_LIBS := $(LIBDIR)/libdl.so.2 $(LIBDIR)/libpthread.so.0 $(LIBDIR)/libc.so.6 $(LIBDIR)/ld-linux-aarch64.so.1
UI_SOURCES := $(addprefix ../ui/,backend.c gpe-raster.c gpe-sprite.c resource-lz.c worker-queue.c native.c firmware-abi.c sha256.c) ../native/sony-lz77.c
DISPLAY_SOURCES := core.c lcd.c frame_consumer.c mp-frame.c abi.c native.c veneers.S
.PHONY: all test abi
all: $(BUILD)/liba7m5-display.so
abi: $(BUILD)/display-abi-generated.h $(BUILD)/ui/abi-generated.h
$(BUILD)/display-abi-generated.h: abi.json gen-abi.py $(ROOT)/usr/lib/libObj.so $(ROOT)/usr/lib/dataflowInfraFramework.so $(ROOT)/usr/lib/libosal_uipc.so $(ROOT)/usr/lib/appFw.so
	mkdir -p $(BUILD)
	PYTHONDONTWRITEBYTECODE=1 python3 gen-abi.py > $(BUILD)/generate-display.log
$(BUILD)/ui/abi-generated.h: ../ui/abi.json ../ui/gen-abi.py $(ROOT)/usr/lib/libObj.so $(ROOT)/usr/lib/libgpe.so $(ROOT)/usr/lib/libosal_uipc.so
	mkdir -p $(BUILD)/ui
	PYTHONDONTWRITEBYTECODE=1 python3 ../ui/gen-abi.py --header $@ --receipt $(BUILD)/ui/abi-validation.json > $(BUILD)/generate-ui.log
$(BUILD)/liba7m5-ui.so: $(UI_SOURCES) $(wildcard ../ui/*.h) $(BUILD)/ui/abi-generated.h Makefile
	TMPDIR=$(BUILD) $(CLANG) $(COMMON) -I../ui -I$(BUILD)/ui -shared $(UI_SOURCES) -Wl,-z,defs,-z,relro,-z,now,-soname,liba7m5-ui.so -Wl,-rpath-link,$(LIBDIR),-rpath-link,$(ROOT)/usr/lib $(ORIGINAL_LIBS) -o $@
$(BUILD)/liba7m5-display.so: $(DISPLAY_SOURCES) mp-native.inc $(wildcard *.h) $(BUILD)/display-abi-generated.h $(BUILD)/liba7m5-ui.so Makefile
	TMPDIR=$(BUILD) $(CLANG) $(COMMON) -I. -I$(BUILD) -shared $(DISPLAY_SOURCES) -L$(BUILD) -l:liba7m5-ui.so -Wl,-z,defs,-z,relro,-z,now,-soname,liba7m5-display.so -Wl,-rpath,'$$ORIGIN',-rpath-link,$(LIBDIR) $(ORIGINAL_LIBS) -o $@
	readelf -d -V $@ > $(BUILD)/display-aarch64-link.txt
	readelf -d -V $(BUILD)/liba7m5-ui.so > $(BUILD)/ui-aarch64-link.txt
test: abi
	PYTHONDONTWRITEBYTECODE=1 python3 $(PROJECT)/tests/display/run.py
