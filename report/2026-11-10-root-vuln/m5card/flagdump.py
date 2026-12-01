#!/usr/bin/env python3
"""真机语义完整版: repair → ... → ConvW。
GetRecordInfo 模拟真机解析真实 MP4: 置 ri[0x94]=1(电影参数)。
武器串 12B(≥11 保 sub_1f25f0 不崩) → 观察 sub_1f2a78 原样链是否被 0x94 路径触发。"""
import sys, struct
sys.path.insert(0, '.')
import harness as H
from unicorn import *
from unicorn.arm64_const import *

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
REPAIR = 0xd8694
SYSTEM_ADDR = 0x7ff7652598
DELTA = 0x61de8000
R = 15187
SLOT = 108401
BASE_ARR = H.POOL + 0x10000 + (SLOT * R & 0xFFFFFFFF)   # 数组记录基址
GOT_SIM = BASE_ARR + 0xc + 1                            # data[1] = GOT 槽首字节
DST = GOT_SIM - 1                                       # 兼容后续用 DST 的地方
img = open('DATABASE.BIN', 'rb').read()

uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
H.load_elf(uc, LIB)
und, _ = H.apply_elf_relocs(uc, LIB)
stubs = H.Stubs()
heap_ptr = H.setup_common(uc, stubs, img, card_image=False)

impl = {"strnlen": stubs.get("strnlen"), "strncpy": stubs.get("strncpy"),
    "memset": stubs.get("memset"), "memcmp": stubs.get("memcmp"),
    "__strncpy_chk": stubs.get("strncpy_chk"), "__stack_chk_fail": stubs.get("brk"),
    "malloc": stubs.get("malloc", heap=heap_ptr), "_Znwm": stubs.get("malloc", heap=heap_ptr),
    "_Znam": stubs.get("malloc", heap=heap_ptr), "realloc": stubs.get("ret0"), "free": stubs.get("ret0"),
    "pthread_mutex_lock": stubs.get("ret0"), "pthread_mutex_unlock": stubs.get("ret0"),
    "pthread_rwlock_rdlock": stubs.get("ret0"), "pthread_rwlock_unlock": stubs.get("ret0")}
for slot, name in und.items():
    uc.mem_write(slot, impl[name].to_bytes(8, "little") if name in impl
                 else stubs.get("ret0").to_bytes(8, "little"))
uc.mem_write(0x1e8a70, stubs.code("ret"))
for a in (0x1F0250, 0x1F18C4):
    uc.mem_write(a, stubs.code("ret"))

MC = 0x64000000
uc.mem_map(MC, 0x1000, UC_PROT_ALL)
def _mc(u, a, s, d):
    dst = u.reg_read(UC_ARM64_REG_X0); src = u.reg_read(UC_ARM64_REG_X1); n = u.reg_read(UC_ARM64_REG_X2)
    if 0 < n < (1 << 24):
        u.mem_write(dst, bytes(u.mem_read(src, n)))
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _mc, begin=MC, end=MC + 4)
for slot, name in und.items():
    if name in ("memcpy", "__memcpy_chk", "memmove", "__memmove_chk"):
        uc.mem_write(slot, MC.to_bytes(8, "little"))

SNP = MC + 0x100
def _snprintf(u, address, size, ud):
    dst = u.reg_read(UC_ARM64_REG_X0)
    x1, x4 = u.reg_read(UC_ARM64_REG_X1), u.reg_read(UC_ARM64_REG_X4)
    def rd(p):
        try:
            b = b''
            for i in range(24):
                c = u.mem_read(p + i, 1)[0]
                if c == 0: break
                b += bytes([c])
            return b
        except Exception:
            return b''
    fmt = rd(x1) if b'%' in rd(x1) else rd(x4)
    out = b''
    if fmt == rd(x4):   # __snprintf_chk: fmt=x4, 变参从 x5
        args = [u.reg_read(UC_ARM64_REG_X5), u.reg_read(UC_ARM64_REG_X6), u.reg_read(UC_ARM64_REG_X7)]
    else:
        args = [u.reg_read(UC_ARM64_REG_X2), u.reg_read(UC_ARM64_REG_X3), u.reg_read(UC_ARM64_REG_X4)]
    ai = 0
    i = 0
    while i < len(fmt) and ai < 3:
        if fmt[i:i+1] == b'%':
            j = fmt.find(b'd', i)
            j2 = fmt.find(b'u', i)
            j = min(x for x in (j, j2) if x > 0) if (j > 0 or j2 > 0) else -1
            if j < 0: break
            spec = fmt[i:j+1].decode()
            out += (spec % (args[ai] & (0xffff if '4' in spec else 0xff))).encode()
            ai += 1
            i = j + 1
        else:
            out += fmt[i:i+1]
            i += 1
    u.mem_write(dst, (out[:31]) + b'\0')
    u.reg_write(UC_ARM64_REG_X0, len(out[:31]))
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _snprintf, begin=SNP, end=SNP + 4)
for slot, name in und.items():
    if name in ("snprintf", "__snprintf_chk", "sprintf", "__sprintf_chk"):
        uc.mem_write(slot, SNP.to_bytes(8, "little"))

GRI = MC + 0x200   # mpr::GetRecordInfo 模拟: 真机解析真实 MP4 → ri[0x94]=1
def _gri(u, a, s, d):
    ri = u.reg_read(UC_ARM64_REG_X2)
    try:
        u.mem_write(ri + 0x94, b'\x01')
    except Exception:
        pass
    u.reg_write(UC_ARM64_REG_X0, 0)
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _gri, begin=GRI, end=GRI + 4)
uc.mem_write(0x42aa98, GRI.to_bytes(8, "little"))   # mpr::GetRecordInfo GOT (PLT 0x8fd90)
stubs.flush(uc)

uc.mem_write(0x4e77a8 + 4, (3).to_bytes(4, 'little'))
for base in (0x4e77bc, 0x4a13dc, 0x4e3c74):
    uc.mem_write(base + 0x80, b"A")
    uc.mem_write(base + 0x80 + 0x7c, (0x7f4d0002).to_bytes(4, 'little'))

SP = (DST - 0x200000) & ~0xFFF
uc.mem_map(SP, 0x500000, UC_PROT_ALL)
uc.mem_write(SP, bytes([0xA5]) * 0x500000)
uc.mem_write(DST + 1, (0x7ff7612000 + 0x7e9a4).to_bytes(8, 'little'))
# --- flagdump: Select(idx1) 后按仲裁 A2 dump 六个门字段 ---
SEL = 0x1ef6f0
RI = H.HEAP + 0x100000
import struct as _s
for idx in (1,):
    uc.mem_write(RI, b'\xCC'*0xc00)
    uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
    uc.reg_write(UC_ARM64_REG_X29, 0)
    uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
    uc.reg_write(UC_ARM64_REG_X0, 0xffffffff)
    uc.reg_write(UC_ARM64_REG_X1, 0x41000000 | idx)
    uc.reg_write(UC_ARM64_REG_X2, RI)
    uc.reg_write(UC_ARM64_REG_X3, 0)
    err = None
    try:
        uc.emu_start(SEL, H.SENTINEL, count=8_000_000)
    except UcError as e:
        err = str(e)
    rc = uc.reg_read(UC_ARM64_REG_X0)
    ri = bytes(uc.mem_read(RI, 0x500))
    print(f"idx={idx} rc={rc:#x} {('ERR ' + err) if err else ''}")
    print(f"  MAIN  ri[0x0d0] = {ri[0x0d0]}   (期望非零)")
    print(f"  NRT   ri[0x1d7] = {ri[0x1d7]}   (期望非零=v6新增)")
    print(f"  THM   ri[0x2de] = {ri[0x2de]}   (期望 0)")
    print(f"  SUB   ri[0x3e5] = {ri[0x3e5]}   (期望 0)")
    print(f"  WAV   ri[0x4ec] = {ri[0x4ec]}   (期望 0)")
    print(f"  NRT路径 ri[0x1d8..] = {ri[0x1d8:0x1d8+56].split(chr(0).encode())[0].decode()[:56]}")
    print(f"  只读  ri[0x024] = {ri[0x024]}   (文件侧 0)")
    print(f"  clip  ri[0x1a]  = {_s.unpack_from('<H', ri, 0x1a)[0]}   (期望 62)")
    print(f"  路径  ri[0xd1..] = {ri[0xd1:0xd1+56].split(chr(0).encode())[0].decode()}")
