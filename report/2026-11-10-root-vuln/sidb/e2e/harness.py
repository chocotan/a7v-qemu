#!/usr/bin/env python3
"""SIDB 写原语 unicorn 指令级 harness（libmpr.so 原指令 + 构造 DATABASE.BIN）。

分层：
  B1  sidb::CreateStringRecord 0x1f2248 直接调用（核心，必做）
  B2  sidb::Load 0x20e65c 起跑（链路，尽力；stub Fsys 为"卡上有该文件"）

运行方式：
  python harness.py --all                 # B1 全部配置 + B2
  python harness.py --b1                  # 只跑 B1 sweep
  python harness.py --b2                  # 只跑 B2

所有产物（反汇编/桩/日志）落在 ./work，不写 /tmp。
"""
import argparse
import json
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(HERE, "work")
LOGS = os.path.join(HERE, "logs")
STUBDIR = os.path.join(WORK, "stubs")

from unicorn import (Uc, UC_ARCH_ARM64, UC_MODE_ARM, UcError, UC_HOOK_MEM_WRITE,
                     UC_HOOK_MEM_READ_UNMAPPED, UC_HOOK_MEM_WRITE_UNMAPPED,
                     UC_HOOK_BLOCK, UC_HOOK_CODE, UC_HOOK_INTR, UC_PROT_ALL)
from unicorn.arm64_const import *
from elftools.elf.elffile import ELFFile

import gen_db

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
LIB_SHA = "23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a"

# ---- fixed addresses (all page aligned) ---------------------------------
TRAMP = 0x60000000          # 桩代码页 RWX
GUARD = 0x60100000          # __stack_chk_guard 存储
HEAP = 0x63000000           # malloc bump 区
STACK = 0x7000000000
SENTINEL = 0x6FFF0000       # ret 到这里 = 正常返回
POOL = 0x100000000          # gp_db[1] 的 10 MiB 媒体池（页对齐）
ONMEM = 0x6A000000          # gp_onmem[1]（真机 malloc(0x3aa00)）
S_GP_ONMEM = 0x506108
CARD = 0x200000000          # "卡上的 DATABASE.BIN" 文件内容（B2 由 Fsys_Read 读入）
FAKE_DELTA = 0x61DE8000     # LAYOUT.md M1 实测：libmpr 基址 = gp_db[1] + 0x61de8000
GOTPLT_OFF = 0x428FE8       # libmpr .got.plt 起点（.got.plt sh_addr）

MAGIC_ADDR = 0x377484       # _ZN4sidb7g_magicE
S_GP_DB = 0x506040          # _ZN4sidb5gp_dbE
GOT_GP_DB = 0x4275E0
GOT_CHK_GUARD = 0x4275E8

ENTRY_CREATE_STRING = 0x1F2248
ENTRY_CREATE_WRAPPER = 0x1F2A78     # sub_1f2a78：strnlen+strncpy+SearchStringRecord+CreateStringRecord
ENTRY_LOAD = 0x20E65C

GUARD_VALUE = 0x1122334455667788
SENT = 0x5A                 # 探针页哨兵

PATH = b"/PRIVATE/M4ROOT/CLIP/C0001.MP4"


# ---------------------------------------------------------------- stubs ---
def asm(name, text):
    os.makedirs(STUBDIR, exist_ok=True)
    s = os.path.join(STUBDIR, name + ".s")
    with open(s, "w") as f:
        f.write(".text\n.global " + name + "\n" + name + ":\n" + text + "\n")
    o = os.path.join(STUBDIR, name + ".o")
    b = os.path.join(STUBDIR, name + ".bin")
    subprocess.run(["aarch64-linux-gnu-as", "-o", o, s], check=True)
    subprocess.run(["aarch64-linux-gnu-objcopy", "-O", "binary", "-j", ".text", o, b], check=True)
    with open(b, "rb") as f:
        return f.read()


STUB_SRC = {
    # __strncpy_chk(dst=x0, src=x1, n=x2, destlen=x3)：n>destlen -> brk（复现 __chk 语义）
    "strncpy_chk": """
    cmp x2, x3
    b.hi 9f
    mov x6, #0
1:  cbz x2, 8f
    ldrb w7, [x1, x6]
    strb w7, [x0, x6]
    add x6, x6, #1
    sub x2, x2, #1
    cbnz w7, 1b
2:  cbz x2, 8f
    strb wzr, [x0, x6]
    add x6, x6, #1
    sub x2, x2, #1
    b 2b
8:  ret
9:  brk #0x1234
    ret
""",
    # strncpy(dst=x0, src=x1, n=x2)  —— sub_1f2a78 用的是 strncpy（cap 0x1000）
    "strncpy": """
    mov x6, #0
1:  cbz x2, 8f
    ldrb w7, [x1, x6]
    strb w7, [x0, x6]
    add x6, x6, #1
    sub x2, x2, #1
    cbnz w7, 1b
2:  cbz x2, 8f
    strb wzr, [x0, x6]
    add x6, x6, #1
    sub x2, x2, #1
    b 2b
8:  ret
""",
    # strnlen(ptr=x0, max=x1)
    "strnlen": """
    mov x2, #0
1:  cmp x2, x1
    b.hs 8f
    ldrb w3, [x0, x2]
    cbz w3, 8f
    add x2, x2, #1
    b 1b
8:  mov x0, x2
    ret
""",
    # memset(dst=x0, val=w1, n=x2)：先按 8 字节块、余数逐字节
    "memset": """
    mov x3, x0
    and x5, x1, #0xff
    mov x6, #0x0101010101010101
    mul x5, x5, x6
    mov x4, #0
1:  add x7, x4, #8
    cmp x7, x2
    b.hi 2f
    str x5, [x3, x4]
    add x4, x4, #8
    b 1b
2:  cmp x4, x2
    b.hs 8f
    strb w1, [x3, x4]
    add x4, x4, #1
    b 2b
8:  ret
""",
    # memcmp(a=x0, b=x1, n=x2)
    "memcmp": """
    mov x3, #0
1:  cmp x3, x2
    b.hs 7f
    ldrb w4, [x0, x3]
    ldrb w5, [x1, x3]
    cmp w4, w5
    b.ne 6f
    add x3, x3, #1
    b 1b
6:  sub w0, w4, w5
    ret
7:  mov w0, #0
    ret
""",
    # malloc(size=x0) -> HEAP 上的 bump 分配（整块预清零）
    # malloc(size=x0) -> bump：返回 cur，cur 前进 align16(cur+size)；内存由 mem_map 预清零
    "malloc": """
    ldr x1, 3f
    ldr x2, [x1]
    add x3, x2, x0
    add x3, x3, #15
    and x3, x3, #0xfffffffffffffff0
    str x3, [x1]
    mov x0, x2
    ret
3:  .quad {heap}
""",
    "ret0": "    mov w0, #0\n    ret\n",
    # 通用：不动 x0（用于返回 *this 的 std::string 成员）
    "ret": "    ret\n",
    "brk": "    brk #0x1234\n    ret\n",
    # Fsys_Open(path, &handle, mode)
    "fsys_open": """
    mov x9, #0x7f01
    str x9, [x1]
    mov w0, #0
    ret
""",
    "fsys_findfirst": "    mov w0, #0\n    ret\n",
    "fsys_close": "    mov w0, #0\n    ret\n",
    # Fsys_Seek(handle, off, whence) -> pos = off
    "fsys_seek": """
    ldr x9, 3f
    str x1, [x9]
    mov w0, #0
    ret
3:  .quad {pos}
""",
    # Fsys_Read 由 Python 侧处理（见 PyCall），这里只留占位
    "fsys_read": """
    ldr x9, 3f
    ldr x10, [x9]
    ldr x11, 4f
    add x11, x11, x10
    ldr x12, 5f
    sub x12, x12, x10
    cmp x2, x12
    csel x13, x2, x12, ls
    mov x14, #0
1:  cmp x14, x13
    b.hs 2f
    ldrb w15, [x11, x14]
    strb w15, [x1, x14]
    add x14, x14, #1
    b 1b
2:  add x10, x10, x13
    str x10, [x9]
    mov w0, w13
    ret
3:  .quad {pos}
4:  .quad {card}
5:  .quad {size}
""",
}


class Stubs:
    def __init__(self):
        self.cur = TRAMP + 0x100
        self.table = {}      # name -> addr
        self.bytes = {}

    def get(self, name, **fmt):
        if name not in self.table:
            src = STUB_SRC[name].format(**fmt) if fmt else STUB_SRC[name]
            code = asm(name if not fmt else name + "_" + "_".join(
                "%s%x" % (k, v) for k, v in sorted(fmt.items())), src)
            self.table[name] = self.cur
            self.bytes[name] = code
            self.cur += (len(code) + 15) & ~15
        return self.table[name]

    def code(self, name, **fmt):
        self.get(name, **fmt)
        for n in self.bytes:
            if n == name or n.startswith(name + "_"):
                return self.bytes[n]
        raise KeyError(name)

    def flush(self, uc):
        for n, a in self.table.items():
            uc.mem_write(a, self.bytes[n])


# ------------------------------------------------------------ elf loader ---
def load_elf(uc, path):
    segs = []
    with open(path, "rb") as f:
        elf = ELFFile(f)
        for ph in elf.iter_segments():
            if ph["p_type"] != "PT_LOAD":
                continue
            vaddr, memsz, filesz = ph["p_vaddr"], ph["p_memsz"], ph["p_filesz"]
            base = vaddr & ~0xFFF
            size = ((vaddr + memsz + 0xFFF) & ~0xFFF) - base
            uc.mem_map(base, size, UC_PROT_ALL)
            data = ph.data()[:filesz]
            if data:
                uc.mem_write(vaddr, data)
            segs.append({"vaddr": vaddr, "memsz": memsz, "filesz": filesz})
    return segs


def apply_elf_relocs(uc, path, base=0):
    """按 ld.so 的规则落地 .rela.dyn / .rela.plt：
       RELATIVE -> base+addend；GLOB_DAT/JUMP_SLOT -> 符号绝对地址（未定义则 0）。
       返回 {got_slot: symbol_name} 供后续按需替换未定义依赖。"""
    und = {}
    n_rel = 0
    with open(path, "rb") as f:
        elf = ELFFile(f)
        dynsym = elf.get_section_by_name(".dynsym")
        for secname in (".rela.dyn", ".rela.plt"):
            sec = elf.get_section_by_name(secname)
            if sec is None:
                continue
            for r in sec.iter_relocations():
                off = r["r_offset"]
                t = r["r_info_type"]
                if t == 1027:                        # R_AARCH64_RELATIVE
                    val = base + r["r_addend"]
                elif t in (1025, 1026):              # GLOB_DAT / JUMP_SLOT
                    sym = dynsym.get_symbol(r["r_info_sym"])
                    if sym["st_shndx"] == "SHN_UNDEF":
                        val = 0
                        und[off] = sym.name
                    else:
                        val = base + sym["st_value"]
                elif t == 257:                       # ABS64
                    sym = dynsym.get_symbol(r["r_info_sym"])
                    val = sym["st_value"]
                    if sym["st_shndx"] == "SHN_UNDEF":
                        und[off] = sym.name
                else:
                    continue
                uc.mem_write(off, (val & 0xFFFFFFFFFFFFFFFF).to_bytes(8, "little"))
                n_rel += 1
    return und, n_rel


# ------------------------------------------------------------- machinery ---
class Trace:
    """块级执行轨迹：记录首次进入的有趣地址与最后 PC。"""

    def __init__(self, uc, maxblocks=200000):
        self.uc = uc
        self.seen = []
        self.seen_set = set()
        self.last = None
        self.n = 0
        self.max = maxblocks
        uc.hook_add(UC_HOOK_BLOCK, self._cb)

    def _cb(self, uc, address, size, ud):
        self.n += 1
        self.last = address
        if address not in self.seen_set and len(self.seen) < self.max:
            self.seen_set.add(address)
            self.seen.append(address)
        return True


PYTRAP = TRAMP + 0x3F000        # 占位入口（只用于触发 Python handler）
PYRET = TRAMP + 0x3F008         # 一条 ret


class PyCall:
    """把某个被调地址变成"Python 实现"：进入即执行 handler，然后跳到 PYRET 返回。"""

    def __init__(self, uc, entry, handler):
        self.uc = uc
        self.handler = handler
        uc.mem_write(PYTRAP, b"\x1f\x20\x03\xd5" * 2)   # nop; nop
        uc.mem_write(PYRET, b"\xc0\x03\x5f\xd6")       # ret
        uc.hook_add(UC_HOOK_CODE, self._cb, begin=entry, end=entry)

    def _cb(self, uc, address, size, ud):
        self.handler(uc)
        uc.reg_write(UC_ARM64_REG_PC, PYRET)
        return True


class HitSet:
    """对指定的少数地址下 CODE 钩子，精确记录"这条指令是否执行到"。"""

    def __init__(self, uc, addrs):
        self.hits = set()
        self.order = []
        for a in addrs:
            uc.hook_add(UC_HOOK_CODE, self._cb, begin=a, end=a)

    def _cb(self, uc, address, size, ud):
        if address not in self.hits:
            self.hits.add(address)
            self.order.append(address)
        return True


class WriteLog:
    """记录落在 [lo, hi] 内的写事件（地址/宽度/值/PC）。"""

    def __init__(self, uc, lo, hi):
        self.events = []
        uc.hook_add(UC_HOOK_MEM_WRITE, self._cb, begin=lo, end=hi)

    def _cb(self, uc, access, address, size, value, ud):
        self.events.append((address, size, value, uc.reg_read(UC_ARM64_REG_PC)))
        return True


def hd(uc, addr, n, width=16):
    d = bytes(uc.mem_read(addr, n))
    out = []
    for i in range(0, len(d), width):
        ch = d[i:i + width]
        out.append("%08x  %-*s  %s" % (addr + i, width * 3,
                                       " ".join("%02x" % b for b in ch),
                                       "".join(chr(b) if 32 <= b < 127 else "." for b in ch)))
    return "\n".join(out)


def setup_common(uc, stubs, db_bytes, card_image=True):
    """映射公共页、落地桩、设 guard、把 DB 放进 gp_db[1] 池。"""
    uc.mem_map(TRAMP, 0x40000, UC_PROT_ALL)
    uc.mem_map(GUARD, 0x1000, UC_PROT_ALL)
    uc.mem_map(HEAP, 0x400000, UC_PROT_ALL)
    uc.mem_map(STACK, 0x100000, UC_PROT_ALL)
    heap_ptr = HEAP
    uc.mem_write(heap_ptr, struct.pack("<QQ", HEAP + 0x1000, HEAP + 0x1000))
    stubs.get("malloc", heap=heap_ptr)
    stubs.flush(uc)

    # stack guard
    uc.mem_write(GOT_CHK_GUARD, GUARD.to_bytes(8, "little"))
    uc.mem_write(GUARD, GUARD_VALUE.to_bytes(8, "little"))

    # 媒体池
    uc.mem_map(POOL, 0xA00000, UC_PROT_ALL)
    uc.mem_write(POOL, db_bytes)

    # gp_db[1] = POOL（GOT[0x4275e0] 已由 RELATIVE/GLOB_DAT 指向 0x506040）
    uc.mem_write(S_GP_DB + 8, POOL.to_bytes(8, "little"))
    # gp_onmem[1]：真机由 sidb::Init malloc(0x3aa00) 得到，这里给等量缓冲区
    uc.mem_map(ONMEM, 0x40000, UC_PROT_ALL)
    uc.mem_write(S_GP_ONMEM + 8, ONMEM.to_bytes(8, "little"))

    if card_image:
        uc.mem_map(CARD, 0xA00000, UC_PROT_ALL)
        uc.mem_write(CARD, db_bytes)
    return heap_ptr


def probe_map(uc, addr, span=0x3000):
    """在 addr 附近映射哨兵页（若已映射则跳过），返回 (lo, hi) 哨兵区间。"""
    lo = (addr - 0x1000) & ~0xFFF
    hi = (addr + 0x2000 + 0xFFF) & ~0xFFF
    if lo < POOL + 0xA00000 and hi > POOL:
        return None
    try:
        uc.mem_map(lo, hi - lo, UC_PROT_ALL)
        uc.mem_write(lo, bytes([SENT]) * (hi - lo))
    except UcError:
        pass
    return lo, hi


def run_b1(spec):
    """B1：直接调用 sidb::CreateStringRecord(mediaId=1, path, len, &out)。"""
    db = gen_db.build(spec["recsize"], spec["count"], spec["used"], PATH,
                      payloadsize=spec.get("payload", 0x90), strblk=spec.get("strblk", 0x95))
    idx = gen_db.find_next_index(db, spec["count"], spec.get("hint", 0))
    prod = (idx * spec["recsize"]) & 0xFFFFFFFF
    t_off = 0x10000 + prod
    T = POOL + t_off

    uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    segs = load_elf(uc, LIB)
    und, n_rel = apply_elf_relocs(uc, LIB)
    stubs = Stubs()
    heap_ptr = setup_common(uc, stubs, db)

    # 未定义依赖 -> 本 harness 实现的桩
    bound = []
    impl = {
        "__strncpy_chk": stubs.get("strncpy_chk"),
        "strnlen": stubs.get("strnlen"),
        "strncpy": stubs.get("strncpy"),
        "memset": stubs.get("memset"),
        "memcmp": stubs.get("memcmp"),
        "__stack_chk_fail": stubs.get("brk"),
        "malloc": stubs.get("malloc", heap=heap_ptr),
        "_Znwm": stubs.get("malloc", heap=heap_ptr),
        "_Znam": stubs.get("malloc", heap=heap_ptr),
        "realloc": stubs.get("ret0"),
        "free": stubs.get("ret0"),
    }
    for slot, name in sorted(und.items()):
        if name in impl:
            uc.mem_write(slot, impl[name].to_bytes(8, "little"))
            bound.append({"got": hex(slot), "sym": name, "to": "stub:" + name})
    # 只保留真正会被走到的桩，其余保持 0（跳到 0 会立刻暴露）

    # SetFlushArea / SetFlushAreaHeader：只维护 g_flushArea_set 里的 std::set，
    # 依赖 libstdc++ 红黑树，与写几何无关 -> 函数入口改 ret（记录在 stub 表）
    for a, why in ((0x1F0250, "sidb::SetFlushAreaHeader"), (0x1F18C4, "sidb::SetFlushArea")):
        uc.mem_write(a, stubs.code("ret"))
        bound.append({"func_entry": hex(a), "sym": why, "to": "stub:ret"})
    stubs.flush(uc)      # 此时桩才全部创建完，统一写入 TRAMP 页

    # 探针页
    probe = probe_map(uc, T)
    sent_before = bytes(uc.mem_read(probe[0], probe[1] - probe[0])) if probe else None
    pre = bytes(uc.mem_read(T - 0x40, 0x140))

    wl = WriteLog(uc, T - 0x200, T + 0x200)
    tr = Trace(uc)
    KEYS = {0x1F23D0: "0x1f23d0 mul w0,w24,w0 (idx*recsize)",
            0x1F23D8: "0x1f23d8 type byte RMW",
            0x1F23FC: "0x1f23fc bl __strncpy_chk",
            0x1F2408: "0x1f2408 strb wzr (NUL terminator)",
            0x1F2414: "0x1f2414 strh len<<1|1 @+8",
            0x1F243C: "0x1f243c stp next=0xffffffff @+4",
            0x1F2474: "0x1f2474 strh checksum @+payloadsize"}
    hits = HitSet(uc, sorted(KEYS))

    # 参数
    pbuf = HEAP + 0x20000
    uc.mem_write(pbuf, PATH + b"\x00")
    outv = HEAP + 0x30000
    uc.mem_write(outv, b"\xee" * 8)
    uc.mem_write(STACK, bytes(0x100))

    via = spec.get("via")
    lenout = HEAP + 0x30010
    uc.mem_write(STACK, bytes(0x100))
    uc.reg_write(UC_ARM64_REG_SP, STACK + 0x80000)
    uc.reg_write(UC_ARM64_REG_X29, 0)
    uc.reg_write(UC_ARM64_REG_LR, SENTINEL)
    if via == "1f2a78":
        # sub_1f2a78(mediaId, path, &idx_out, &len_out)
        entry = ENTRY_CREATE_WRAPPER
        uc.mem_write(outv, b"\xee" * 8)
        uc.mem_write(lenout, b"\xee" * 8)
        uc.reg_write(UC_ARM64_REG_X0, 1)
        uc.reg_write(UC_ARM64_REG_X1, pbuf)
        uc.reg_write(UC_ARM64_REG_X2, outv)
        uc.reg_write(UC_ARM64_REG_X3, lenout)
    else:
        entry = ENTRY_CREATE_STRING
        uc.reg_write(UC_ARM64_REG_X0, 1)
        uc.reg_write(UC_ARM64_REG_X1, pbuf)
        uc.reg_write(UC_ARM64_REG_X2, len(PATH))
        uc.reg_write(UC_ARM64_REG_X3, outv)

    err = None
    pc = None
    try:
        uc.emu_start(entry, SENTINEL, count=4_000_000)
    except UcError as e:
        err = str(e)
    try:
        pc = uc.reg_read(UC_ARM64_REG_PC)
        w0 = uc.reg_read(UC_ARM64_REG_X0) & 0xFFFFFFFF
        lr = uc.reg_read(UC_ARM64_REG_LR)
        fault_regs = {"x0": hex(uc.reg_read(UC_ARM64_REG_X0)),
                      "x1": hex(uc.reg_read(UC_ARM64_REG_X1)),
                      "x2": hex(uc.reg_read(UC_ARM64_REG_X2)),
                      "x3": hex(uc.reg_read(UC_ARM64_REG_X3)),
                      "lr": hex(lr)}
    except UcError:
        w0 = None
        fault_regs = None

    post = bytes(uc.mem_read(T - 0x40, 0x140))
    ev = wl.events
    got_hits = [e for e in ev
                if POOL + FAKE_DELTA <= e[0] < POOL + FAKE_DELTA + 0x01000000]
    res = {
        "kind": "B1%s" % ("+wrapper" if spec.get("via") else ""),
        "entry": hex(entry),
        "spec": {k: (hex(v) if isinstance(v, int) else v) for k, v in spec.items()},
        "db": {"recsize": hex(spec["recsize"]), "count": spec["count"],
               "used_bits": spec["used"], "payloadsize": hex(spec.get("payload", 0x90)),
               "len": len(db), "idx_findnextindex": idx, "prod_u32": hex(prod)},
        "expected_write_addr": hex(T),
        "expected_write_off_from_pool": hex(t_off),
        "return_w0": w0,
        "returned_normally": pc == SENTINEL,
        "pc_end": hex(pc) if pc is not None else None,
        "fault_regs": fault_regs,
        "trace_tail": [hex(a) for a in tr.seen[-12:]],
        "emu_error": err,
        "blocks_executed": tr.n,
        "reached_key_pcs": {KEYS[a]: (a in hits.hits) for a in sorted(KEYS)},
        "stub_strncpy_chk_entered": stubs.table["strncpy_chk"] in tr.seen_set,
        "writes_near_target": [{"addr": hex(a), "off": hex(a - T), "size": s,
                                "val": hex(v), "pc": hex(p)} for a, s, v, p in ev],
        "write_count_near_target": len(ev),
        "fake_got_writes": [{"addr": hex(a), "libmpr_off": hex(a - POOL - FAKE_DELTA),
                             "size": s, "val": hex(v), "pc": hex(p)}
                            for a, s, v, p in got_hits],
        "target_dump_before": hd_bytes(pre, T - 0x40),
        "target_dump_after": hd_bytes(post, T - 0x40),
        "stubs_bound": bound,
        "relocs_applied": n_rel,
        "undef_symbols_seen": len(und),
        "segs": segs,
    }
    # 期望 vs 实测
    exp = bytearray(pre)
    base = T - 0x40
    def put(off, data):
        for i, b in enumerate(data):
            exp[off - base + i] = b
    put(T + 0, bytes([(pre[T - base] & 0xF0) | 1]))
    put(T + 4, (0xFFFFFFFF).to_bytes(4, "little"))
    put(T + 8, ((len(PATH) << 1) | 1).to_bytes(2, "little"))
    put(T + 10, PATH)
    put(T + 10 + len(PATH), b"\x00")
    chk = gen_db.calc_checksum(bytes(exp), T - base, spec.get("payload", 0x90)) % gen_db.MOD_REC
    put(T + spec.get("payload", 0x90), chk.to_bytes(2, "little"))
    res["expected_bytes_match"] = bytes(exp) == post
    res["expected_vs_actual_diff"] = [
        {"off_from_T": i - (T - base), "exp": exp[i], "got": post[i]}
        for i in range(len(exp)) if exp[i] != post[i]][:32]
    res["expected_rec_chk"] = hex(chk)
    if probe:
        changed = [(probe[0] + i) for i in range(len(sent_before))
                   if sent_before[i] != bytes(uc.mem_read(probe[0] + i, 1))[0]]
        res["probe_page"] = {"lo": hex(probe[0]), "hi": hex(probe[1]),
                             "touched_addrs": [hex(a) for a in changed[:64]],
                             "touched_count": len(changed)}
    return res


def hd_bytes(b, base):
    out = []
    for i in range(0, len(b), 16):
        ch = b[i:i + 16]
        out.append("%08x  %-*s  %s" % (base + i, 48,
                                       " ".join("%02x" % x for x in ch),
                                       "".join(chr(x) if 32 <= x < 127 else "." for x in ch)))
    return "\n".join(out)


def _sso_string(uc, obj, text):
    """在 obj 处构造一个 libstdc++ __cxx11::basic_string（SSO，len<=15）。"""
    b = text if isinstance(text, bytes) else text.encode()
    assert len(b) <= 15
    buf = bytearray(0x20)
    buf[0:8] = (obj + 16).to_bytes(8, "little")     # _M_p -> _M_local_buf
    buf[8:16] = len(b).to_bytes(8, "little")        # _M_string_length
    buf[16:16 + len(b)] = b
    uc.mem_write(obj, bytes(buf))


def run_b2(spec):
    """B2：从 sidb::Load 0x20e65c 起跑，Fsys 全部 stub 成"卡上就有这份 DATABASE.BIN"。"""
    db = bytearray(gen_db.build(spec["recsize"], spec["count"], spec["used"], PATH,
                                payloadsize=spec.get("payload", 0x90),
                                strblk=spec.get("strblk", 0x95)))
    corrupt = spec.get("corrupt")
    if corrupt == "magic":
        db[3] ^= 0xFF
    elif corrupt == "hdrck":
        db[0x200] ^= 0xFF
    elif corrupt == "chunk0":
        db[0x4001] ^= 0x40
    db = bytes(db)
    uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    segs = load_elf(uc, LIB)
    und, n_rel = apply_elf_relocs(uc, LIB)
    stubs = Stubs()
    heap_ptr = setup_common(uc, stubs, db)
    fsys_pos = HEAP + 0x100
    uc.mem_write(fsys_pos, (0).to_bytes(8, "little"))

    bound = []
    impl = {
        "__strncpy_chk": stubs.get("strncpy_chk"),
        "strncpy": stubs.get("strncpy"),
        "strnlen": stubs.get("strnlen"),
        "memset": stubs.get("memset"),
        "memcmp": stubs.get("memcmp"),
        "__stack_chk_fail": stubs.get("brk"),
        "malloc": stubs.get("malloc", heap=heap_ptr),
        "_Znwm": stubs.get("malloc", heap=heap_ptr),
        "_Znam": stubs.get("malloc", heap=heap_ptr),
        "realloc": stubs.get("ret0"),
        "free": stubs.get("ret0"),
        # Fsys：卡上 DATABASE.BIN 存在且内容 = 我们构造的 10 MiB 镜像
        "Fsys_FindFirst": stubs.get("fsys_findfirst"),
        "Fsys_Open": stubs.get("fsys_open"),
        "Fsys_Close": stubs.get("fsys_close"),
        "Fsys_Read": PYTRAP,
        "Fsys_Seek": stubs.get("fsys_seek", pos=fsys_pos),
    }
    generic = []
    for slot, name in sorted(und.items()):
        if name in impl:
            uc.mem_write(slot, impl[name].to_bytes(8, "little"))
            bound.append({"got": hex(slot), "sym": name, "to": "stub"})
        else:
            uc.mem_write(slot, stubs.get("ret0").to_bytes(8, "little"))
            generic.append(name)
            bound.append({"got": hex(slot), "sym": name, "to": "stub:ret0(generic)"})
    # 内部但与本链无关的重函数：入口改 ret（逐条记录）
    internal_stub = [(0x1E8A70, "sub_1e8a70 (日志/事件发射)"),
                     (0x1F0250, "sidb::SetFlushAreaHeader"),
                     (0x1F18C4, "sidb::SetFlushArea"),
                     (0x1F3A68, "sub_1f3a68 (flushArea 收尾)")]
    for a, why in internal_stub:
        uc.mem_write(a, stubs.code("ret"))
        bound.append({"func_entry": hex(a), "sym": why, "to": "stub:ret"})
    stubs.flush(uc)

    st_read = {"n": 0}

    def fsys_read(uc_):
        buf = uc_.reg_read(UC_ARM64_REG_X1)
        ln = uc_.reg_read(UC_ARM64_REG_X2)
        pos = int.from_bytes(bytes(uc_.mem_read(fsys_pos, 8)), "little")
        n = max(0, min(ln, 0xA00000 - pos))
        if n:
            uc_.mem_write(buf, bytes(uc_.mem_read(CARD + pos, n)))
        uc_.mem_write(fsys_pos, (pos + n).to_bytes(8, "little"))
        uc_.reg_write(UC_ARM64_REG_X0, n)
        st_read["n"] += 1

    PyCall(uc, PYTRAP, fsys_read)

    # mpr::msidconv 表按真机形态预置：slot0=伪媒体 0x7f4d0001，slot1..3 空闲
    MSIDCONV = 0x4E77BC
    uc.mem_write(MSIDCONV, b"_")
    uc.mem_write(MSIDCONV + 0x7C, (0x7F4D0001).to_bytes(4, "little"))
    for i in (1, 2, 3):
        uc.mem_write(MSIDCONV + i * 0x80 + 0x7C, (0xFFFFFFFF).to_bytes(4, "little"))

    # 两个 std::string 实参（Load 只用它们拼路径，Fsys 已 stub）
    s1, s2 = HEAP + 0x40000, HEAP + 0x40040
    _sso_string(uc, s1, "E:")
    _sso_string(uc, s2, "/DATABASE.BIN")
    uc.mem_write(STACK, bytes(0x100))

    tr = Trace(uc)
    KEYS = {0x20EC58: "0x20ec58 memcmp(magic,16)",
            0x20EC70: "0x20ec70 CalcChecksum(hdr,0x3ffc)",
            0x20ED2C: "0x20ed2c 位图分块校验和循环起点",
            0x20ED78: "0x20ed78 校验全通过 -> gp_onmem memset",
            0x20EDD0: "0x20edd0 位图统计 usedRecordNum",
            0x20EA3C: "0x20ea3c Load 记录遍历循环头",
            0x20EA5C: "0x20ea5c recsize = hdr[0x30]",
            0x20EA64: "0x20ea64 mul w0,w22,w0 (idx*recsize)",
            0x20F064: "0x20f064 Load 返回路径"}
    hits = HitSet(uc, sorted(KEYS))
    err = None
    pc = None
    uc.reg_write(UC_ARM64_REG_SP, STACK + 0x80000)
    uc.reg_write(UC_ARM64_REG_LR, SENTINEL)
    uc.reg_write(UC_ARM64_REG_X0, 1)          # mediaId
    uc.reg_write(UC_ARM64_REG_X1, ord("E"))   # 盘符
    uc.reg_write(UC_ARM64_REG_X2, s1)
    uc.reg_write(UC_ARM64_REG_X3, s2)
    uc.reg_write(UC_ARM64_REG_X4, 0)          # a4=0 -> 全长 0xa00000 模式
    uc.reg_write(UC_ARM64_REG_X5, 0)
    fault_regs = None
    try:
        uc.emu_start(ENTRY_LOAD, SENTINEL, count=20_000_000)
    except UcError as e:
        err = str(e)
    try:
        pc = uc.reg_read(UC_ARM64_REG_PC)
        w0 = uc.reg_read(UC_ARM64_REG_X0) & 0xFFFFFFFF
        fault_regs = {k: hex(uc.reg_read(v)) for k, v in
                      (("x0", UC_ARM64_REG_X0), ("x1", UC_ARM64_REG_X1),
                       ("x2", UC_ARM64_REG_X2), ("x3", UC_ARM64_REG_X3),
                       ("lr", UC_ARM64_REG_LR))}
    except UcError:
        w0 = None
    # Load 之后 gp_db[1] 里的 DB 镜像是否被解析/回填
    after = bytes(uc.mem_read(POOL, 0x10100))
    return {
        "kind": "B2",
        "corrupt": corrupt,
        "entry": hex(ENTRY_LOAD),
        "db": {"recsize": hex(spec["recsize"]), "count": spec["count"],
               "used_bits": spec["used"]},
        "return_w0": w0,
        "returned_normally": pc == SENTINEL,
        "pc_end": hex(pc) if pc is not None else None,
        "fault_regs": fault_regs,
        "emu_error": err,
        "trace_tail": [hex(a) for a in tr.seen[-16:]],
        "blocks_executed": tr.n,
        "reached_key_pcs": {KEYS[a]: (a in hits.hits) for a in sorted(KEYS)},
        "hits_in_order": [hex(a) for a in hits.order],
        "stubs_bound": bound,
        "fsys_read_calls": st_read["n"],
        "fsys_read_total_pos": int.from_bytes(
            bytes(uc.mem_read(fsys_pos, 8)), "little"),
        "generic_ret0_count": len(generic),
        "generic_ret0_syms": sorted(set(generic)),
        "relocs_applied": n_rel,
        "db_image_after_pool_head": hd_bytes(after[:0x60], 0),
        "db_image_rec0_slot": hd_bytes(after[0x10000:0x10030], 0x10000),
        "db_status": int.from_bytes(bytes(uc.mem_read(0x4E77A8 + 4, 4)), "little"),
        "segs": segs,
    }


# ------------------------------------------------------------------ main ---
SPECS = [
    {"name": "R1_inpool", "recsize": 0x20000, "count": 2, "used": [0]},
    {"name": "R2_64k_probe", "recsize": 0x7FFF0000, "count": 2, "used": [0]},
    {"name": "R3_idx2_probe", "recsize": 0x30000000, "count": 3, "used": [0, 1]},
    {"name": "R4_gotplt_start", "recsize": 0x62200FE8, "count": 2, "used": [0]},
    {"name": "R5_gotplt_jumpslot", "recsize": 0x62201000, "count": 2, "used": [0]},
    {"name": "R6_got_strncpy_chk_slot", "recsize": 0x62203E70, "count": 2, "used": [0]},
    {"name": "R8_u32_wrap", "recsize": 0x80000001, "count": 3, "used": [0, 1]},
    {"name": "R7_via_1f2a78", "recsize": 0x20000, "count": 2, "used": [0], "via": "1f2a78"},
]


B2_SPECS = [
    {"name": "L1_load_ok", "recsize": 0x20000, "count": 2, "used": [0]},
    # 负对照：证明"接受"确实由 magic/校验和把关，不是桩放水
    {"name": "L2_neg_magic", "recsize": 0x20000, "count": 2, "used": [0], "corrupt": "magic"},
    {"name": "L3_neg_hdrck", "recsize": 0x20000, "count": 2, "used": [0], "corrupt": "hdrck"},
    {"name": "L4_neg_chunk0", "recsize": 0x20000, "count": 2, "used": [0], "corrupt": "chunk0"},
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--b1", action="store_true")
    ap.add_argument("--b2", action="store_true")
    ap.add_argument("--only", default=None)
    args = ap.parse_args()
    os.makedirs(WORK, exist_ok=True)
    os.makedirs(LOGS, exist_ok=True)
    do_b1 = args.all or args.b1 or not (args.b1 or args.b2)
    do_b2 = args.all or args.b2

    if do_b1:
        for spec in SPECS:
            if args.only and args.only != spec["name"]:
                continue
            r = run_b1(spec)
            p = os.path.join(LOGS, "b1_%s.json" % spec["name"])
            with open(p, "w") as f:
                json.dump(r, f, indent=2, ensure_ascii=False)
            print("[B1 %-22s] exp=%s rc=%s ok_norm=%s match=%s writes=%d err=%s" % (
                spec["name"], r["expected_write_addr"], r["return_w0"],
                r["returned_normally"], r["expected_bytes_match"],
                r["write_count_near_target"], r["emu_error"]))
            for e in r["writes_near_target"]:
                print("        write @ %s (T%+d) size=%d val=%s pc=%s" % (
                    e["addr"], int(e["off"], 16) if not e["off"].startswith("-")
                    else -int(e["off"][1:], 16), e["size"], e["val"], e["pc"]))
            for d in r["fake_got_writes"]:
                print("        >> fake libmpr +%s  %s" % (d["libmpr_off"], d["addr"]))
            if r["expected_vs_actual_diff"]:
                print("        diff(n=%d) %s" % (len(r["expected_vs_actual_diff"]),
                                                 r["expected_vs_actual_diff"][:6]))
    if do_b2:
        for spec in B2_SPECS:
            r = run_b2(spec)
            p = os.path.join(LOGS, "b2_%s.json" % spec["name"])
            with open(p, "w") as f:
                json.dump(r, f, indent=2, ensure_ascii=False)
            print("[B2 %-22s] rc=%s ok_norm=%s blocks=%d err=%s hits=%d/%d" % (
                spec["name"], r["return_w0"], r["returned_normally"],
                r["blocks_executed"], r["emu_error"],
                sum(r["reached_key_pcs"].values()), len(r["reached_key_pcs"])))
            print("        last: %s" % r["trace_tail"][-6:])


if __name__ == "__main__":
    main()
