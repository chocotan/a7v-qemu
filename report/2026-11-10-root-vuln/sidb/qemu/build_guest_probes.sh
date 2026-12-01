#!/bin/bash
# Run from final/a7m5-qemu2 (or adjust ROOT below).
set -euo pipefail
ROOT=${ROOT:-$(pwd)}
D="$ROOT/runtime/research/sd-sidb-budget-20261111"
CRT=(
  --target=aarch64-linux-gnu -fuse-ld=lld -nostdlib -O2 -fPIE -pie
  -fno-stack-protector -Wl,-e,_start -Wl,--export-dynamic
  -Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1 -Wl,-rpath,/usr/lib
  -Wl,-rpath-link,"$ROOT/runtime/prepared/root/usr/lib"
  -Wl,-rpath-link,"$ROOT/runtime/prepared/root/usr/lib/aarch64-linux-gnu"
  -Wl,-rpath-link,"$ROOT/runtime/prepared/root/lib/aarch64-linux-gnu"
  -Wl,--no-as-needed
  -L"$ROOT/runtime/prepared/root/usr/lib"
  -L"$ROOT/runtime/prepared/root/usr/lib/aarch64-linux-gnu"
  -L"$ROOT/runtime/prepared/root/lib/aarch64-linux-gnu"
)
LIBC="$ROOT/runtime/prepared/root/lib/aarch64-linux-gnu/libc-2.31.so"
LIBDL="$ROOT/runtime/prepared/root/lib/aarch64-linux-gnu/libdl-2.31.so"
LIBCXX="$ROOT/runtime/prepared/root/usr/lib/aarch64-linux-gnu/libstdc++.so.6.0.28"
LIBGCC="$ROOT/runtime/prepared/root/usr/lib/libgcc_s.so.1"
LIBM="$ROOT/runtime/prepared/root/lib/aarch64-linux-gnu/libm-2.31.so"
clang "${CRT[@]}" "$D/guest_got_system.c" "$LIBC" "$LIBDL" -o "$D/guest_got_system"
clang "${CRT[@]}" "$D/guest_update_exploit.c" "$LIBC" "$LIBDL" -o "$D/guest_update_exploit"
clang++ "${CRT[@]}" -std=c++17 -fno-exceptions -fno-rtti "$D/guest_load_exploit.cpp" \
  "$LIBC" "$LIBDL" "$LIBCXX" "$LIBGCC" "$LIBM" -o "$D/guest_load_exploit"
clang++ "${CRT[@]}" -std=c++17 -fno-exceptions -fno-rtti "$D/guest_fsys_load.cpp" \
  "$LIBC" "$LIBDL" "$LIBCXX" "$LIBGCC" "$LIBM" -o "$D/guest_fsys_load"
clang --target=aarch64-linux-gnu -fPIC -shared -nostdlib -O2 -fno-stack-protector \
  "$D/sd-ap-observe-padfake.c" -o "$D/sd-ap-observe-padfake.so"
