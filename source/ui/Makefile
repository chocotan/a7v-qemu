PROJECT := $(abspath ../..)
BUILD := $(PROJECT)/runtime/research/ui-build
ROOT := $(PROJECT)/runtime/prepared/root
CLANG ?= clang
CC ?= cc
SOURCES := backend.c gpe-raster.c gpe-sprite.c resource-lz.c worker-queue.c native.c firmware-abi.c sha256.c ../native/sony-lz77.c
COMMON := -std=c11 -O2 -g -Wall -Wextra -Werror -fPIC -I. -I$(BUILD) -pthread
LIBDIR := $(ROOT)/lib/aarch64-linux-gnu
DSO := $(BUILD)/liba7m5-ui.so

.PHONY: all abi test
all: $(DSO)
abi: $(BUILD)/abi-generated.h
$(BUILD)/abi-generated.h: abi.json gen-abi.py $(ROOT)/usr/lib/libgpe.so $(ROOT)/usr/lib/libObj.so $(ROOT)/usr/lib/libosal_uipc.so
	mkdir -p $(BUILD)
	PYTHONDONTWRITEBYTECODE=1 python3 gen-abi.py --root $(ROOT) --header $@ --receipt $(BUILD)/abi-validation.json
$(DSO): $(SOURCES) $(wildcard *.h) check-build.py Makefile $(BUILD)/abi-generated.h
	TMPDIR=$(BUILD) $(CLANG) --target=aarch64-linux-gnu -fuse-ld=lld -nostdlib -mno-outline-atomics $(COMMON) \
		-isystem /usr/aarch64-linux-gnu/include -shared $(SOURCES) -Wl,-z,defs,-z,relro,-z,now,-soname,liba7m5-ui.so \
		-Wl,-rpath-link,$(LIBDIR),-rpath-link,$(ROOT)/usr/lib \
		$(LIBDIR)/libdl.so.2 $(LIBDIR)/libpthread.so.0 $(LIBDIR)/libc.so.6 $(LIBDIR)/ld-linux-aarch64.so.1 -o $@
	readelf -d -V $@ > $(BUILD)/aarch64-link.txt
	PYTHONDONTWRITEBYTECODE=1 python3 check-build.py

test: $(BUILD)/abi-generated.h
	PYTHONDONTWRITEBYTECODE=1 CC="$(CC)" python3 $(PROJECT)/tests/ui/run.py
