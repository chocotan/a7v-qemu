#!/usr/bin/env python3
"""隔离微测: libstdc++ operator+= 在 unicorn 里是否正常工作。"""
import sys, struct
sys.path.insert(0, '.')
import harness as H
from unicorn import *
from unicorn.arm64_const import *
import loadcpp

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
H.load_elf(uc, LIB)
und, _ = H.apply_elf_relocs(uc, LIB)
stubs = H.Stubs()
heap_ptr = H.setup_common(uc, stubs, b'\0' * 0x10000, card_image=False)
impl = {"strnlen": stubs.get("strnlen"), "strncpy": stubs.get("strncpy"),
    "memset": stubs.get("memset"), "memcmp": stubs.get("memcmp"),
    "malloc": stubs.get("malloc", heap=heap_ptr), "_Znwm": stubs.get("malloc", heap=heap_ptr),
    "_Znam": stubs.get("malloc", heap=heap_ptr), "realloc": stubs.get("ret0"), "free": stubs.get("ret0")}
for slot, name in und.items():
    uc.mem_write(slot, impl[name].to_bytes(8, "little") if name in impl
                 else stubs.get("ret0").to_bytes(8, "little"))
MC = 0x64000000
uc.mem_map(MC, 0x2000, UC_PROT_ALL)
def _mc(u, a, s, d):
    dst = u.reg_read(UC_ARM64_REG_X0); src = u.reg_read(UC_ARM64_REG_X1); n = u.reg_read(UC_ARM64_REG_X2)
    if 0 < n < (1 << 24): u.mem_write(dst, bytes(u.mem_read(src, n)))
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _mc, begin=MC, end=MC + 4)
for slot, name in und.items():
    if name in ("memcpy", "__memcpy_chk", "memmove"):
        uc.mem_write(slot, MC.to_bytes(8, "little"))
stubs.flush(uc)

cpp_exports, cpp_und = loadcpp.load_cpp(uc, None)
for slot, name in und.items():
    if name in cpp_exports: uc.mem_write(slot, cpp_exports[name].to_bytes(8, "little"))
STRL = MC + 0x800
off_b = (stubs.get("strnlen") - (STRL + 4)) >> 2
uc.mem_write(STRL, struct.pack('<I', 0x92800001))
uc.mem_write(STRL + 4, struct.pack('<I', 0x14000000 | (off_b & 0x3FFFFFF)))
uc.mem_write(0x3000000000 + 0x1ef18, STRL.to_bytes(8, "little"))
_ia = {}
for s2, n2 in und.items():
    if n2 in impl: _ia[n2] = int.from_bytes(bytes(uc.mem_read(s2, 8)), 'little')
for cs, cn in cpp_und.items():
    if cn in _ia and _ia[cn]: uc.mem_write(cs, _ia[cn].to_bytes(8, "little"))
    elif cn in ("memcpy", "__memcpy_chk", "memmove"): uc.mem_write(cs, MC.to_bytes(8, "little"))
    elif cn == "__stack_chk_fail": uc.mem_write(cs, stubs.get("brk").to_bytes(8, "little"))
    elif cn == "strlen": uc.mem_write(cs, STRL.to_bytes(8, "little"))
    else: uc.mem_write(cs, stubs.get("ret0").to_bytes(8, "little"))
stubs.flush(uc)

# SSO string "A" @ BUF (std::string: {ptr@0, size@8, {buf@16 | cap@16}})
uc.mem_map(H.HEAP + 0x500000, 0x20000, UC_PROT_ALL)
BUF = H.HEAP + 0x500000
uc.mem_write(BUF + 0, (BUF + 16).to_bytes(8, 'little'))
uc.mem_write(BUF + 8, (1).to_bytes(8, 'little'))
uc.mem_write(BUF + 16, b'A\0' + b'\0' * 14)
ARG = H.HEAP + 0x510000
uc.mem_write(ARG, b'/PRIVATE/M4ROOT\0')

OPADD = cpp_exports["_ZNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEpLEPKc"]
print("op+= @", hex(OPADD))
uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
uc.reg_write(UC_ARM64_REG_X0, BUF)
uc.reg_write(UC_ARM64_REG_X1, ARG)
TRACE = []
uc.hook_add(UC_HOOK_CODE, lambda u, a, s, d: TRACE.append(a), begin=OPADD, end=OPADD + 0x60)
try:
    uc.emu_start(OPADD, H.SENTINEL, count=5_000_000)
    print("rc =", hex(uc.reg_read(UC_ARM64_REG_X0)))
except UcError as e:
    print("EXC:", e, "PC=", hex(uc.reg_read(UC_ARM64_REG_PC)))
ptr = int.from_bytes(bytes(uc.mem_read(BUF, 8)), 'little')
sz = int.from_bytes(bytes(uc.mem_read(BUF + 8, 8)), 'little')
data = bytes(uc.mem_read(BUF + 16, 32))
print("after: ptr=%#x size=%d sso=%r" % (ptr, sz, data[:sz if sz < 16 else 16]))
print("trace len:", len(TRACE), [hex(x) for x in TRACE[-6:]])
