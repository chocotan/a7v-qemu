#!/bin/sh
# dis.sh ELF START END  -> objdump window
A=/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/appFw.so
exec aarch64-linux-gnu-objdump -d --no-show-raw-insn --start-address=$2 --stop-address=$3 "$A"
