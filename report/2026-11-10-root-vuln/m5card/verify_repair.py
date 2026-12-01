#!/usr/bin/env python3
"""干净极简：repair 入口一次 → 4 钩 → 武器写验证。"""
import sys, struct
sys.path.insert(0, '.')
import harness as H
from unicorn import *
from unicorn.arm64_const import *

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
REPAIR = 0xd8694
SYSTEM_ADDR = 0x7ff7652598
DELTA = 0x61de8000
R = 16229
T_dev = (DELTA + 0x42d4b0 - 1 - 0x10000 - 10) & 0xFFFFFFFF
DST = H.POOL + 0x10000 + T_dev + 10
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
stubs.flush(uc)

# 状态（三张 msidconv 表 + dbStatus + drive）
uc.mem_write(0x4e77a8 + 4, (3).to_bytes(4, 'little'))
for base in (0x4e77bc, 0x4a13dc, 0x4e3c74):
    uc.mem_write(base + 0x80, b"A")
    uc.mem_write(base + 0x80 + 0x7c, (0x7f4d0002).to_bytes(4, 'little'))

# 哨兵 + system 哨兵
SP = (DST - 0x200000) & ~0xFFF
uc.mem_map(SP, 0x500000, UC_PROT_ALL)
uc.mem_write(SP, bytes([0xA5]) * 0x500000)
uc.mem_write(DST + 1, (0x7ff7612000 + 0x7e9a4).to_bytes(8, 'little'))
SYSP = SYSTEM_ADDR & ~0xFFF
uc.mem_map(SYSP, 0x1000, UC_PROT_ALL)
uc.mem_write(SYSTEM_ADDR, stubs.code("ret0"))
stubs.flush(uc)
sys_hits = []
uc.hook_add(UC_HOOK_CODE, lambda u, a, s, d: sys_hits.append(u.reg_read(UC_ARM64_REG_X0)),
            begin=SYSTEM_ADDR, end=SYSTEM_ADDR + 4)

# 4 个关键钩
LOG = []
def _bad(u, access, address, size, value, ud):
    regs = [u.reg_read(r) for r in (UC_ARM64_REG_X0, UC_ARM64_REG_X1, UC_ARM64_REG_X2, UC_ARM64_REG_X3, UC_ARM64_REG_X4, UC_ARM64_REG_X19, UC_ARM64_REG_X20, UC_ARM64_REG_X21, UC_ARM64_REG_X22, UC_ARM64_REG_X23, UC_ARM64_REG_X24, UC_ARM64_REG_X25, UC_ARM64_REG_X26, UC_ARM64_REG_X27)]
    print("  [FAULT] addr=%#x size=%d val=%#x pc=%#x lr=%#x regs=%s" % (address, size, value,
          u.reg_read(UC_ARM64_REG_PC), u.reg_read(UC_ARM64_REG_LR), [hex(x) for x in regs]))
    return False
uc.hook_add(UC_HOOK_MEM_UNMAPPED, _bad)
def mk(addr, tag, fn=None):
    def _h(u, a, s, d):
        LOG.append(tag + ((" " + fn(u)) if fn else ""))
    uc.hook_add(UC_HOOK_CODE, _h, begin=addr, end=addr + 4)
mk(0x1edf20, "[sub_1edf20 entry]", lambda u: "drive=%#x pathidx=%#x clip=%#x date=%#x" % (u.reg_read(UC_ARM64_REG_X1), u.reg_read(UC_ARM64_REG_X2), u.reg_read(UC_ARM64_REG_X3), u.reg_read(UC_ARM64_REG_X4)))
mk(0x1ee068, "[sub_1edf20 suffix]", lambda u: "dst=%#x offset=%#x len=%#x text=%r" % (
    u.reg_read(UC_ARM64_REG_X19), u.reg_read(UC_ARM64_REG_X21), u.reg_read(UC_ARM64_REG_X21),
    bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X19), 48))))
mk(0x210404, "[w24变体门]", lambda u: "w24=%#x %s" % (u.reg_read(UC_ARM64_REG_X24), "→create链!" if u.reg_read(UC_ARM64_REG_X24) else "→modify链"))
mk(0x210bf8, "[w2门]", lambda u: "w2=%#x w23=%#x %s" % (u.reg_read(UC_ARM64_REG_X2), u.reg_read(UC_ARM64_REG_X23), "→0x210c50" if u.reg_read(UC_ARM64_REG_X2) else "→0x210bfc"))
mk(0x210bfc, "[0x210bfc]", lambda u: "w23=%#x %s" % (u.reg_read(UC_ARM64_REG_X23), "→0x210c00(refcount)" if u.reg_read(UC_ARM64_REG_X23) else "→0x210c60(字符串)"))
mk(0x210c60, "[0x210c60]", lambda u: "ri+0x3e5=%#x ri+0x2de=%#x ri+0x1d7=%#x ri+0xd0=%#x" % (
    u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x3e5,1)[0], u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x2de,1)[0],
    u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x1d7,1)[0], u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0xd0,1)[0]))
mk(0x210c98, "[0x210c98]", lambda u: "0x1d7=%d 0xd0=%d" % (
    u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x1d7,1)[0], u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0xd0,1)[0]))
mk(0x210af0, "[SearchArray ret]", lambda u: "w0=%#x %s" % (u.reg_read(UC_ARM64_REG_X0), "→CreateArray@210c14" if u.reg_read(UC_ARM64_REG_X0) else "→0x210af4(字符串)"))
mk(0x210c24, "[CreateArray ret]", lambda u: "w0=%#x" % u.reg_read(UC_ARM64_REG_X0))
mk(0x210414, "[0x71c门]", lambda u: "ri+0x71c=%#x %s" % (u.reg_read(UC_ARM64_REG_X0), "→modify链(sub_1f25f0)" if u.reg_read(UC_ARM64_REG_X0)==1 else "→create链(sub_1f2a78)"))
mk(0x210430, "[0x71c判定]", lambda u: "w0=%#x" % u.reg_read(UC_ARM64_REG_X0))
mk(0x2107ec, "[0x71c≠1分支]", lambda u: "w0=%#x" % u.reg_read(UC_ARM64_REG_X0))
mk(0x2107f4, "[create链入口]", lambda u: "ri+0x3e5=%#x ri+0x2de=%#x ri+0x1d7=%#x ri+0xd0=%#x" % (
    u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x3e5,1)[0], u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x2de,1)[0],
    u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x1d7,1)[0], u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0xd0,1)[0]))
mk(0x2107dc, "[modify链入口]", lambda u: "ri+0x71c=%#x" % u.reg_read(UC_ARM64_REG_X0))
def _restore71c(u,a,s,d):
    x4=u.reg_read(UC_ARM64_REG_X4)
    LOG.append("  [restore 0x71c] ri=%#x 0x71c=%#x" % (x4, u.mem_read(x4+0x71c,4)[0] if x4 else 0))
uc.hook_add(UC_HOOK_CODE, _restore71c, begin=0x1ef49c, end=0x1ef49c+4)
def _restore71c2(u,a,s,d):
    x19=u.reg_read(UC_ARM64_REG_X19)
    LOG.append("  [restore 0x71c@1ef4a4] x19(ri)=%#x 0x71c=%#x" % (x19, int.from_bytes(u.mem_read(x19+0x71c,4),'little') if x19 else 0))
uc.hook_add(UC_HOOK_CODE, _restore71c2, begin=0x1ef4a4, end=0x1ef4a4+4)
mk(0x210c60, "[chain2入口]", lambda u: "0x3e5=%d 0x2de=%d 0x1d7=%d 0xd0=%d" % (
    u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x3e5,1)[0], u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x2de,1)[0],
    u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x1d7,1)[0], u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0xd0,1)[0]))
mk(0x210af4, "[0x94路径]", lambda u: "reached")
mk(0x1f25f0, "[sub_1f25f0]", lambda u: "field=%r len=%d" % (bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), 20)).split(b'\0')[0][:16], 0))
mk(0x1f2a78, "[sub_1f2a78]", lambda u: "field=%r" % bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), 8)))
mk(0x1f2248, "[CreateStringRecord]", lambda u: "len=%d %r" % (u.reg_read(UC_ARM64_REG_X2), bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), min(u.reg_read(UC_ARM64_REG_X2), 24)))))
mk(0x1f2b68, "[CreateBinaryRecord]", lambda u: "len=%d" % u.reg_read(UC_ARM64_REG_X2))

CTR = H.HEAP + 0x200000
OUT = H.HEAP + 0x200100
uc.mem_write(CTR, (0).to_bytes(8, 'little'))
uc.mem_write(OUT, (0).to_bytes(8, 'little'))
uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
uc.reg_write(UC_ARM64_REG_X29, 0)
uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
for i, v in enumerate((1, 0, CTR, OUT)):
    uc.reg_write(UC_ARM64_REG_X0 + i, v)
try:
    uc.emu_start(REPAIR, H.SENTINEL, count=80_000_000)
    print("repair rc =", hex(uc.reg_read(UC_ARM64_REG_X0)))
except UcError as e:
    print("repair EXC:", e, "PC=", hex(uc.reg_read(UC_ARM64_REG_PC)))
print("counter =", int.from_bytes(uc.mem_read(CTR, 8), 'little'))
for l in LOG:
    print(" ", l)
off = DST - SP
page = bytes(uc.mem_read(SP, 0x20000))
slot = int.from_bytes(page[off + 1:off + 9], 'little')
print("\nstrnlen@got 槽 = %#x (system=%#x)" % (slot, SYSTEM_ADDR), "✓✓✓" if slot == SYSTEM_ADDR else "✗")
good = [h for h in sys_hits if h]
if good:
    print("system arg:", bytes(uc.mem_read(good[0], 120)).split(b'\0')[0])
print("RESULT:", "FULL CHAIN VIA REPAIR ✓✓✓" if slot == SYSTEM_ADDR else "INCOMPLETE")
