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
SYSP = SYSTEM_ADDR & ~0xFFF
uc.mem_map(SYSP, 0x1000, UC_PROT_ALL)
uc.mem_write(SYSTEM_ADDR, stubs.code("ret0"))
stubs.flush(uc)
sys_hits = []
uc.hook_add(UC_HOOK_CODE, lambda u, a, s, d: sys_hits.append(u.reg_read(UC_ARM64_REG_X0)),
            begin=SYSTEM_ADDR, end=SYSTEM_ADDR + 4)

LOG = []
def mk(addr, tag, fn=None):
    def _h(u, a, s, d):
        LOG.append(tag + ((" " + fn(u)) if fn else ""))
    uc.hook_add(UC_HOOK_CODE, _h, begin=addr, end=addr + 4)
mk(0x210414, "[0x71c门]", lambda u: "%#x %s" % (u.reg_read(UC_ARM64_REG_X0), "modify" if u.reg_read(UC_ARM64_REG_X0)==1 else "type3/create"))
mk(0x210af4, "[0x94路径]")
mk(0x210c60, "[chain2入口]", lambda u: "1d7=%d d0=%d" % (u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0x1d7,1)[0], u.mem_read(u.reg_read(UC_ARM64_REG_X20)+0xd0,1)[0]))
TRIG_ARGS = []
def _t25(u,a,s,d):
    x1 = u.reg_read(UC_ARM64_REG_X1)
    try: s1 = bytes(u.mem_read(x1, 6))
    except Exception: s1 = b''
    if s1 == b'A:/PRI' or s1.startswith(b'A:/P'):
        TRIG_ARGS.append((u.reg_read(UC_ARM64_REG_X0), x1, u.reg_read(UC_ARM64_REG_X2), u.reg_read(UC_ARM64_REG_X3), u.reg_read(UC_ARM64_REG_X4), u.reg_read(UC_ARM64_REG_X5), u.reg_read(UC_ARM64_REG_X6)))
uc.hook_add(UC_HOOK_CODE, _t25, begin=0x1f25f0, end=0x1f25f0+4)
mk(0x1f25f0, "[sub_1f25f0]", lambda u: "%r" % bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), 14)).split(b'\0')[0])
mk(0x1f2a78, "[sub_1f2a78]", lambda u: "%r" % bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), 14)).split(b'\0')[0])
mk(0x1f2248, "[CreateString]", lambda u: "len=%d %r" % (u.reg_read(UC_ARM64_REG_X2), bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), min(u.reg_read(UC_ARM64_REG_X2), 20)))))
mk(0x1f2b68, "[CreateBinary]", lambda u: "len=%d" % u.reg_read(UC_ARM64_REG_X2))
def _bad(u, access, address, size, value, ud):
    print("  [FAULT] addr=%#x pc=%#x lr=%#x" % (address, u.reg_read(UC_ARM64_REG_PC), u.reg_read(UC_ARM64_REG_LR)))
    return False
uc.hook_add(UC_HOOK_MEM_UNMAPPED, _bad)

# === 模拟 sidb::Load 的 g_binaryArrayHash 注册(idx4 原始内容) ===
def _call(addr, args, tag):
    uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000); uc.reg_write(UC_ARM64_REG_X29, 0)
    uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
    for i, v in enumerate(args): uc.reg_write(UC_ARM64_REG_X0 + i, v)
    uc.emu_start(addr, H.SENTINEL, count=2_000_000)
    return uc.reg_read(UC_ARM64_REG_X0)

RAW = bytes(img[0x10000 + 4*R + 0xc: 0x10000 + 4*R + 0x2c])   # idx4 原始32B
BUF = H.HEAP + 0x300000
uc.mem_write(BUF, RAW)
h = _call(0x1e9be8, (BUF, 0x20), "binary_hash")               # sidbhash::binary_hash
print("Load 模拟: binary_hash(idx4 raw) =", hex(h))
tbl = 0x4fbe08 + 0x1fe8                                       # g_binaryArrayHash[slot1]
r = _call(0x1e9a34, (tbl, h & 0xffffffff, 4), "regist")       # sidbhash::regist(tbl, hash, idx=4)
print("Load 模拟: regist → 槽1表 @", hex(tbl), "rc =", hex(r))

CTR = H.HEAP + 0x200000
OUT = H.HEAP + 0x200100
uc.mem_write(CTR, (0).to_bytes(8, 'little'))
uc.mem_write(OUT, (0).to_bytes(8, 'little'))
uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
uc.reg_write(UC_ARM64_REG_X29, 0)
uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
# === L1/L2/L3 实验: Update入口补 PRM4 态, 真GOT槽→记录实参+返回32512 桩 ===
import struct as _s
FAKE = MC + 0x400
stub_hits = []
def _fake(u, a, s, d):
    x0 = u.reg_read(UC_ARM64_REG_X0)
    lr = u.reg_read(UC_ARM64_REG_LR)
    try: b = bytes(u.mem_read(x0, 56)).split(b'\0')[0]
    except Exception: b = b'?'
    stub_hits.append((b, lr))
    u.reg_write(UC_ARM64_REG_X0, 32512)
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _fake, begin=FAKE, end=FAKE + 4)
uc.mem_write(FAKE, _s.pack('<I', 0xd65f03c0))
uc.mem_write(0x42d4b0, FAKE.to_bytes(8, 'little'))

CREATE_ARR = 0x1f2dcc
ev = []
def _ca(u, a, s, d): ev.append(('CreateArray', len(stub_hits)))
uc.hook_add(UC_HOOK_CODE, _ca, begin=CREATE_ARR, end=CREATE_ARR + 4)
def _sf(u, a, s, d): ev.append(('strnlen', len(stub_hits)))
uc.hook_add(UC_HOOK_CODE, _sf, begin=FAKE, end=FAKE + 4)
UPDATE = 0x210f00
patched = [False]
def _upd(u, a, s, d):
    ri = u.reg_read(UC_ARM64_REG_X1)
    if not patched[0] and ri:
        u.mem_write(ri + 0x1d7, b'\x01')
        u.mem_write(ri + 0x1d8, b'A:/PRIVATE/M4ROOT/CLIP/C0062M01.XML\x00')
        u.mem_write(ri + 0x24, b'\x01')
        patched[0] = True
        print('[Update入口] 已补 NRT=1/XML路径/只读=1 @', hex(ri))
uc.hook_add(UC_HOOK_CODE, _upd, begin=UPDATE, end=UPDATE + 4)

for i, v in enumerate((1, 0, CTR, OUT)):
    uc.reg_write(UC_ARM64_REG_X0 + i, v)
try:
    uc.emu_start(REPAIR, H.SENTINEL, count=120_000_000)
    print('REPAIR 完成, rc =', hex(uc.reg_read(UC_ARM64_REG_X0)))
except UcError as e:
    print('!! 崩溃:', e, 'PC =', hex(uc.reg_read(UC_ARM64_REG_PC)))
print('strnlen 调用序列(前10):')
for i, (h, lr) in enumerate(stub_hits[:10]):
    print(f'  {i}: lr={lr:#x} arg={h[:44]!r}')
print('总数:', len(stub_hits))
print('事件序:', ev)
print('L1(NRT先于MAIN):', '✓' if any(b'C0062M01.XML' in h for h,_ in stub_hits[:4]) else '?')
print('L2(异常长度下存活到MAIN):', '✓' if any(b'0062.M' in h[:44] for h,_ in stub_hits) else '✗ 未到达/未存活')
