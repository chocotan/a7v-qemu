#!/usr/bin/env python3
"""真入口终验: ProvisionalRepairM4(0xded48) 全链（Fsys 目录枚举模拟卡上媒体）。"""
import sys, struct
sys.path.insert(0, '.')
import harness as H
from unicorn import *
from unicorn.arm64_const import *

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
PRM4 = 0xded48
SYSTEM_ADDR = 0x7ff7652598
DELTA = 0x61de8000
R = 15187
SLOT = 108401
BASE_ARR = H.POOL + 0x10000 + (SLOT * R & 0xFFFFFFFF)
GOT_SIM = BASE_ARR + 0xc + 1

# 模拟卡: 触发 MP4(真内容太重, 只需名字可枚举+可开) + C0062 + C0002 + XML
TRIG = "C0062;mkdir -p t;mount -t ext2 -L A7C2DUMP t;mount -t ext2 mmca2 t;cd t;. m;echo 0062.MP4"
FILES = {"MAIN/CLIP": [TRIG.encode(), b"C0062.MP4", b"C0002.MP4"]}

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
for a in (0x1F0250, 0x1F18C4, 0x1f3a68):
    uc.mem_write(a, stubs.code("ret"))
uc.mem_write(0x110b3c, stubs.code("ret0"))           # GetRecordInfo 模拟(成功)

MC = 0x64000000
uc.mem_map(MC, 0x2000, UC_PROT_ALL)
def _mc(u, a, s, d):
    dst = u.reg_read(UC_ARM64_REG_X0); src = u.reg_read(UC_ARM64_REG_X1); n = u.reg_read(UC_ARM64_REG_X2)
    if 0 < n < (1 << 24):
        u.mem_write(dst, bytes(u.mem_read(src, n)))
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _mc, begin=MC, end=MC + 4)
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
    args = ([u.reg_read(UC_ARM64_REG_X5), u.reg_read(UC_ARM64_REG_X6), u.reg_read(UC_ARM64_REG_X7)]
            if fmt == rd(x4) else
            [u.reg_read(UC_ARM64_REG_X2), u.reg_read(UC_ARM64_REG_X3), u.reg_read(UC_ARM64_REG_X4)])
    i = 0; ai = 0
    while i < len(fmt) and ai < 3:
        if fmt[i:i+1] == b'%':
            j = next((x for x in (fmt.find(b'd', i), fmt.find(b'u', i)) if x > 0), -1)
            if j < 0: break
            spec = fmt[i:j+1].decode()
            out += (spec % (args[ai] & (0xffff if '4' in spec else 0xff))).encode()
            ai += 1; i = j + 1
        else:
            out += fmt[i:i+1]; i += 1
    u.mem_write(dst, out[:31] + b'\0')
    u.reg_write(UC_ARM64_REG_X0, len(out[:31]))
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _snprintf, begin=SNP, end=SNP + 4)
for slot, name in und.items():
    if name in ("memcpy", "__memcpy_chk", "memmove", "__memmove_chk"):
        uc.mem_write(slot, MC.to_bytes(8, "little"))
    if name in ("snprintf", "__snprintf_chk", "sprintf", "__sprintf_chk"):
        uc.mem_write(slot, SNP.to_bytes(8, "little"))
stubs.flush(uc)

# Fsys_FindFirst/FindNext 模拟: 枚举 CLIP/ 的真实文件名
FF = MC + 0x300
FN = MC + 0x304
FFIDX = H.HEAP + 0x280000
CLIP_FILES = [TRIG.encode(), b"C0062.MP4", b"C0002.MP4"]
def _pat(u, p):
    try:
        b = b''
        for i in range(140):
            c = u.mem_read(p + i, 1)[0]
            if c == 0: break
            b += bytes([c])
        return b
    except Exception:
        return b''
def _serve(u, buf, idx):
    u.mem_write(FFIDX, idx.to_bytes(8, 'little'))
    u.mem_write(buf, CLIP_FILES[idx] + b'\0' + b'\0' * 16)
FFN = [0, 0, []]
def _ff(u, a, s, d):
    pat = _pat(u, u.reg_read(UC_ARM64_REG_X0)); buf = u.reg_read(UC_ARM64_REG_X2)
    FFN[0] += 1
    if FFN[0] <= 8: FFN[2].append(('FF', 'lr=' + hex(u.reg_read(UC_ARM64_REG_LR)), pat[:60]))
    if pat.endswith(b'*.*') and b'CLIP' in pat:
        _serve(u, buf, 0); u.reg_write(UC_ARM64_REG_X0, 0)
    elif pat.endswith(b'*.*'):
        u.reg_write(UC_ARM64_REG_X0, 2)      # 其他 *.* 目录: 空
    else:
        u.reg_write(UC_ARM64_REG_X0, 0)      # 目录/盘符存在性检查: 存在
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
def _fn(u, a, s, d):
    FFN[1] += 1
    buf = u.reg_read(UC_ARM64_REG_X0)
    idx = int.from_bytes(u.mem_read(FFIDX, 8), 'little') + 1
    if idx < len(CLIP_FILES):
        _serve(u, buf, idx); u.reg_write(UC_ARM64_REG_X0, 0)
    else:
        u.reg_write(UC_ARM64_REG_X0, 0x12)
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _ff, begin=FF, end=FF + 4)
uc.hook_add(UC_HOOK_CODE, _fn, begin=FN, end=FN + 4)
for slot, name in und.items():
    if name == "Fsys_FindFirst":
        uc.mem_write(slot, FF.to_bytes(8, "little"))
    if name == "Fsys_FindNext":
        uc.mem_write(slot, FN.to_bytes(8, "little"))
stubs.flush(uc)

# 状态: 三张 msidconv + dbStatus + onmem
uc.mem_write(0x4e77a8 + 4, (3).to_bytes(4, 'little'))
for base in (0x4e77bc, 0x4a13dc, 0x4e3c74):
    uc.mem_write(base + 0x80, b"A")
    uc.mem_write(base + 0x80 + 0x7c, (0x7f4d0002).to_bytes(4, 'little'))
    # msidconv 条目 +1..+101 = 装载路径(100B)
    uc.mem_write(base + 0x80 + 1, b"/PRIVATE/M4ROOT" + b"\0" * 86)

# 哨兵 + system
SP = (GOT_SIM - 0x200000) & ~0xFFF
uc.mem_map(SP, 0x500000, UC_PROT_ALL)
uc.mem_write(SP, bytes([0xA5]) * 0x500000)
uc.mem_write(GOT_SIM, (0x7ff7612000 + 0x7e9a4).to_bytes(8, 'little'))
SYSP = SYSTEM_ADDR & ~0xFFF
uc.mem_map(SYSP, 0x1000, UC_PROT_ALL)
uc.mem_write(SYSTEM_ADDR, stubs.code("ret0"))
stubs.flush(uc)

# === 加载 libstdc++ 并绑定 C++ 符号 ===
import loadcpp
cpp_exports, cpp_und = loadcpp.load_cpp(uc, None)
print("libstdc++ exports:", len(cpp_exports))
bound = 0
for slot, name in und.items():
    if name in cpp_exports:
        uc.mem_write(slot, cpp_exports[name].to_bytes(8, "little"))
        bound += 1
print("libmpr C++ GOT 绑定:", bound)
# 校验 += 符号绑定
_chk = "_ZNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEpLEPKc"
for slot2, name2 in und.items():
    if name2 == _chk:
        v = int.from_bytes(bytes(uc.mem_read(slot2, 8)), 'little')
        print("op+= GOT:", hex(slot2), "值:", hex(v), "cpp_exports:", hex(cpp_exports.get(_chk, 0)))
        break
# libstdc++ 自身依赖: 绑到 harness 桩
cpp_bound = 0
for cslot, cname in cpp_und.items():
    a = None
    if cname in impl: a = int.from_bytes(bytes(uc.mem_read(0x1 if False else 0, 0)) or b'') # 占位
for cslot, cname in cpp_und.items():
    if cname in impl:
        pass
# 直接复用 impl 池的地址: 重建地址查找表
_impl_addr = {}
for slot2, name2 in und.items():
    if name2 in impl:
        _impl_addr[name2] = int.from_bytes(bytes(uc.mem_read(slot2, 8)), 'little')
# strlen 桩 = strnlen(x, -1)
import struct as _s
STRL_PAGE = MC + 0x800
off_b = (stubs.get("strnlen") - (STRL_PAGE + 4)) >> 2
uc.mem_write(STRL_PAGE, _s.pack('<I', 0x92800001))
uc.mem_write(STRL_PAGE + 4, _s.pack('<I', 0x14000000 | (off_b & 0x3FFFFFF)))
for cslot, cname in cpp_und.items():
    if cname == "strlen":
        uc.mem_write(cslot, STRL_PAGE.to_bytes(8, "little"))
        cpp_bound += 1
for cslot, cname in cpp_und.items():
    if cname in _impl_addr and _impl_addr[cname]:
        uc.mem_write(cslot, _impl_addr[cname].to_bytes(8, "little"))
        cpp_bound += 1
    elif cname in ("memcpy","__memcpy_chk","memmove","__memmove_chk"):
        uc.mem_write(cslot, MC.to_bytes(8, "little")); cpp_bound += 1
    elif cname in ("snprintf","__snprintf_chk","sprintf","__sprintf_chk"):
        uc.mem_write(cslot, SNP.to_bytes(8, "little")); cpp_bound += 1
    elif cname == "__stack_chk_fail":
        uc.mem_write(cslot, stubs.get("brk").to_bytes(8, "little")); cpp_bound += 1
    else:
        uc.mem_write(cslot, stubs.get("ret0").to_bytes(8, "little")); cpp_bound += 1
print("libstdc++ 依赖绑定:", cpp_bound, "/", len(cpp_und))
# 强写 libstdc++ PLT GOT 中关键槽(以运行时读回为准)
_STRLEN_GOT = 0x3000000000 + 0x1ef18
uc.mem_write(_STRLEN_GOT, STRL_PAGE.to_bytes(8, "little"))
print("strlen GOT 强写 →", hex(int.from_bytes(bytes(uc.mem_read(_STRLEN_GOT, 8)), 'little')))
# 扫全 .rela.plt: 找其他零值/垃圾槽并列出符号名
from elftools.elf.elffile import ELFFile as _E
from elftools.elf.relocation import RelocationSection as _R
_bad = []
with open(loadcpp.LIBSTDCPP, "rb") as _f:
    _e = _E(_f)
    _ds = _e.get_section_by_name(".dynsym")
    for _sn in (".rela.dyn", ".rela.plt"):
        _sec = _e.get_section_by_name(_sn)
        if _sec is None: continue
        for _r in _sec.iter_relocations():
            if _r["r_info_type"] in (1025, 1026):
                _nm = _ds.get_symbol(_r["r_info_sym"]).name
                if _nm in ("strlen","strcpy","strcmp","strchr","strcat","strncmp","memchr","strrchr"):
                    _g = 0x3000000000 + _r["r_offset"]
                    _v = int.from_bytes(bytes(uc.mem_read(_g, 8)), "little")
                    if _v < 0x100000:
                        _bad.append((_nm, hex(_g)))
print("零值关键槽:", _bad[:8])
for g, tag in ((0x3000000000+0x1e0138, "GOT 1e0138(_M_append?)"), (0x3000000000+0x1ef18, "GOT 1ef18(strlen?)")):
    print(tag, hex(int.from_bytes(bytes(uc.mem_read(g, 8)), 'little')))
sys_hits = []
uc.hook_add(UC_HOOK_CODE, lambda u, a, s, d: sys_hits.append(u.reg_read(UC_ARM64_REG_X0)),
            begin=SYSTEM_ADDR, end=SYSTEM_ADDR + 4)

LOG = []
OPADD = 0x3000139e10
SP_ENTRY = H.STACK + 0x80000 - 0x13b0
WATCH = SP_ENTRY + 0x168
WMARK = []
def _wm(u, access, addr, size, value, ud):
    if addr == WATCH:
        WMARK.append((hex(u.reg_read(UC_ARM64_REG_PC)), hex(value)))
uc.hook_add(UC_HOOK_MEM_WRITE, _wm)
def mk(addr, tag, fn=None):
    def _h(u, a, s, d):
        LOG.append(tag + ((" " + fn(u)) if fn else ""))
    uc.hook_add(UC_HOOK_CODE, _h, begin=addr, end=addr + 4)
mk(0xd8694, "[RepairM4Inconsistencies被调]")   # 若内部转调
mk(0x1f2248, "[CreateString]")
mk(0x1f2dcc, "[CreateArrayBinary]", lambda u: "")
mk(0x1f2b68, "[CreateBinary]", lambda u: "len=%d" % u.reg_read(UC_ARM64_REG_X2))
mk(0x210f00, "[sidb::Update]")
mk(0x20f900, "[ConvW]")
mk(0x1ef6f0, "[Select]")
mk(0x1f1d9c, "[Delete]")
mk(0xddc38, "[GetLoadPath后]", lambda u: "x2buf=%r" % bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X2), 24)).split(b'\0')[0])
mk(0xddc6c, "[+=#1后]", lambda u: "this=%#x size=%d data=%r" % (0, int.from_bytes(u.mem_read(0x700007dc20+8,8),'little'), b''))
STRW=[0x700007dc20]
def _rdstr(u, p):
    try:
        ptr=int.from_bytes(u.mem_read(p,8),'little'); sz=int.from_bytes(u.mem_read(p+8,8),'little')
        if sz<200: return bytes(u.mem_read(ptr if ptr!=p+16 else p+16, min(sz,60)))
        return b'LONG?%d'%sz
    except Exception as ex: return b'ERR'
mk(0xddc68, "[+=#1前]", lambda u: "arg=%r str=%r" % (bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), 12)).split(b'\0')[0], _rdstr(u, u.reg_read(UC_ARM64_REG_X0))))
THIS = [0]
def _savethis(u, a, s, d): THIS[0] = u.reg_read(UC_ARM64_REG_X0)
uc.hook_add(UC_HOOK_CODE, _savethis, begin=0xddc68, end=0xddc68+4)
mk(0xddc6c, "[+=#1后]", lambda u: "str=%r" % _rdstr(u, THIS[0]))
mk(0xddde8, "[构建完成]", lambda u: "pat_str=%r" % bytes(u.mem_read(int.from_bytes(u.mem_read(u.reg_read(UC_ARM64_REG_SP)+0x210,8) or b'\0'*8,'little') or 0, 60)).split(b'\0')[0])
OPADD = 0x3000139e10
mk(0x3000139e28, "[strlen前GOT]", lambda u: "got=%#x arg=%r" % (
    int.from_bytes(u.mem_read(0x3000000000+0x1ef18,8),'little'),
    bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X0),8)).split(b'\0')[0]))
mk(0x3000009a740, "[strlen PLT后]")
mk(0x3000139e2c, "[op+=.strlen后]", lambda u: "len=%d" % u.reg_read(UC_ARM64_REG_X0))
mk(0x3000139e54, "[op+=.转_M_append]", lambda u: "this=%#x size=%d" % (u.reg_read(UC_ARM64_REG_X0), int.from_bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X0)+8,8),'little')))
mk(OPADD, "[op+=入口]", lambda u: "arg=%r this=%#x" % (bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), 20)).split(b'\0')[0], u.reg_read(UC_ARM64_REG_X0)))
mk(0x3000139e28, "[strlen前GOT]", lambda u: "got=%#x arg=%r" % (
    int.from_bytes(u.mem_read(0x3000000000+0x1ef18,8),'little'),
    bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X0),8)).split(b'\0')[0]))
mk(0x3000009a740, "[strlen PLT后]")
mk(0x3000139e2c, "[op+=.strlen后]", lambda u: "len=%d" % u.reg_read(UC_ARM64_REG_X0))
mk(0x3000139e54, "[op+=.转_M_append]", lambda u: "this=%#x size=%d" % (u.reg_read(UC_ARM64_REG_X0), int.from_bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X0)+8,8),'little')))
mk(OPADD, "[op+=入口]", lambda u: "arg=%r this=%#x" % (bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X1), 20)).split(b'\0')[0], u.reg_read(UC_ARM64_REG_X0)))
SEQ=[]
for _a, _t in ((0x300009a730,'PLT.adrp'),(0x300009a734,'PLT.ldr'),(0x300009a73c,'PLT.br'),(0x64000800,'STRL入口'),(0x60000130,'strnlen入口')):
    def _hh(u,a,s,d,t=_t):
        SEQ.append((t, 'x0=%r'%bytes(u.mem_read(u.reg_read(UC_ARM64_REG_X0),6)).split(b'\0')[0] if u.reg_read(UC_ARM64_REG_X0)>0x1000 else hex(u.reg_read(UC_ARM64_REG_X0)), 'x17=%#x'%u.reg_read(UC_ARM64_REG_X17)))
    uc.hook_add(UC_HOOK_CODE, _hh, begin=_a, end=_a+4)
mk(0x20de68, "[GetRootSet]")
mk(0xdf040, "[主循环.size]", lambda u: "size=%d idx=%d" % (u.reg_read(UC_ARM64_REG_X0), u.reg_read(UC_ARM64_REG_W21)))
mk(0xdf018, "[迭代器装载]", lambda u: "sp168=%#x sp80=%#x(+8=%#x)" % (
    int.from_bytes(u.mem_read(u.reg_read(UC_ARM64_REG_SP)+0x168,8),'little'),
    int.from_bytes(u.mem_read(u.reg_read(UC_ARM64_REG_SP)+0x80,8),'little'),
    int.from_bytes(u.mem_read(u.reg_read(UC_ARM64_REG_SP)+0x80,8),'little')+8))
mk(0xdf060, "[cancel检查]", lambda u: "[sp+108]=%#x vs +8=%#x" % (u.reg_read(UC_ARM64_REG_X0), u.reg_read(UC_ARM64_REG_X23)))
mk(0xdf550, "[del分支]", lambda u: "b.ls not taken (v57[20]>v73)")
mk(0xdf570, "[Delete#1]")
mk(0xdf598, "[清理.size]", lambda u: "size=%d idx=%d" % (u.reg_read(UC_ARM64_REG_X0), u.reg_read(UC_ARM64_REG_W21)))

# 直接单测 STRL
TBUF = H.HEAP + 0x2a0000
uc.mem_write(TBUF, b'ABCDEF\0')
uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
uc.reg_write(UC_ARM64_REG_X0, TBUF)
try:
    uc.emu_start(STRL_PAGE, H.SENTINEL, count=100000)
    print("STRL('ABCDEF') =", uc.reg_read(UC_ARM64_REG_X0))
except UcError as e:
    print("STRL EXC:", e, hex(uc.reg_read(UC_ARM64_REG_PC)))
import struct as _ss
print("STRL code:", bytes(uc.mem_read(STRL_PAGE, 8)).hex(), " strnlen stub @", hex(stubs.get("strnlen")))

# 运行时指令 dump: op+= 的 bl 是否被改
import struct as _si
_w = bytes(uc.mem_read(0x3000139e10, 0x50))
print("op+= code @runtime:", _w.hex())
for _off in range(0, 0x50, 4):
    _insn = _si.unpack_from('<I', _w, _off)[0]
    if (_insn >> 26) == 0x25:  # BL
        _imm = _insn & 0x3FFFFFF
        if _imm & 0x2000000: _imm -= 0x4000000
        print("bl @", hex(0x3000139e10+_off), "→", hex(0x3000139e10+_off + (_imm<<2)))

print("PRM4前桩检查: STRL=", bytes(uc.mem_read(0x64000800, 8)).hex(),
      " strnlen=", bytes(uc.mem_read(0x60000130, 8)).hex(),
      " GOT1ef18=", hex(int.from_bytes(uc.mem_read(0x3000000000+0x1ef18,8),'little')))

CTR = H.HEAP + 0x200000
A5 = H.HEAP + 0x200100
A4 = H.HEAP + 0x200200
uc.mem_write(CTR, (0).to_bytes(8, 'little'))
uc.mem_write(A5, (0).to_bytes(8, 'little'))
uc.mem_write(A4, b'\x00' * 64)
uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
uc.reg_write(UC_ARM64_REG_X29, 0)
uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
# ProvisionalRepairM4(a0=slot1, a1=0, a2=0, a3=CTR, a4=A4, a5=A5)
for i, v in enumerate((1, 0, 0, CTR, A4, A5)):
    uc.reg_write(UC_ARM64_REG_X0 + i, v)
try:
    uc.emu_start(PRM4, H.SENTINEL, count=150_000_000)
    print("PRM4 rc =", hex(uc.reg_read(UC_ARM64_REG_X0)))
except UcError as e:
    print("PRM4 EXC:", e, "PC=", hex(uc.reg_read(UC_ARM64_REG_PC)))
print("counter =", int.from_bytes(uc.mem_read(CTR, 8), 'little'))
for l in LOG[:30]:
    print(" ", l)
off = GOT_SIM - SP
page = bytes(uc.mem_read(SP, 0x500000))
slot = int.from_bytes(page[off:off + 8], 'little')
print("\nGOT 槽 = %#x (system=%#x)" % (slot, SYSTEM_ADDR), "✓✓✓" if slot == SYSTEM_ADDR else "✗")
good = [h for h in sys_hits if h]
if good:
    print("system arg:", bytes(uc.mem_read(good[0], 130)).split(b'\0')[0])
print("WATCH[sp+0x168] 写入:", WMARK[:8])
print("Fsys 调用: FindFirst=%d FindNext=%d" % (FFN[0], FFN[1]), "patterns:", FFN[2][:4])
print("PLT链:", SEQ[:12])
print("RESULT:", "FULL CHAIN VIA ProvisionalRepairM4 ✓✓✓" if slot == SYSTEM_ADDR else "INCOMPLETE")
