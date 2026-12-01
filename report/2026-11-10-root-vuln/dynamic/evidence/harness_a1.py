#!/usr/bin/env python3
"""A1: 动态执行 libmpr.so 0x33448c (getImageInfo) 的越界写循环，量测真实写几何。

原指令：整个 0x33448c 函数体从 .text 原样执行（含 memset(a2,0,0x1cc)、
        str w25,[x3],#4 / str w0,[x3] / stur w0,[x3,#-8] / cmp+b.hi 循环）。
替换点（全部在 --patches 中输出）：
        0x331234 count 来源（真实函数读 iref dimg.refcount，无法在无完整 metabox 下伪造）
        0x3333a4 extent 取值（kuna 反编译显示它依赖 iloc 头校验 0x330058）
        0x333b0c / 0x334358 判定函数、日志 PLT、memset PLT、lock PLT
用法：
    harness_a1.py --count 39 --slots 1 --json out.json
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_INTR, UcError
from unicorn.arm64_const import *

import uc_common as C

ENTRY = 0x33448C
BUF_LEN = 0x1CC            # memset(a2,0,0x1cc)
CANARY_OFF = 0x1D0         # 0x336f94: a2 = sp+0x58, canary = sp+0x228
STRIDE = 0xC
COUNT_FIELD = 4            # 第一条 extent 从 a2+4 开始

GUARD_VALUE = 0x1122334455667788
CANARY_SENTINEL = bytes.fromhex("deadbeefcafebabe")
FILL_HEAD = 0xAA           # a2 .. a2+0x400 预填，用来区分 memset 与真实写


def run(lib, count, valid_slots, a2, max_insns, verbose, real_count=False, refcount=0x27,
        real_extent=False):
    uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    segs = C.load_elf(uc, lib)
    C.setup_pages(uc, stack_size=4 * 1024 * 1024)

    # --- external deps -------------------------------------------------
    tramp = C.TRAMP_BASE
    patches = []

    def place(code, note, addr=None):
        nonlocal tramp
        if addr is None:
            addr = tramp
            tramp += 0x100
        uc.mem_write(addr, code)
        patches.append((addr, note))
        return addr

    # memset 实现（原 PLT 0x8ee30 被改成绝对跳转）
    m = place(C.asm("stub_memset", rebuild=False), "memset@plt(0x8ee30) -> real memset 实现")
    C.patch_abs_branch(uc, 0x8EE30, m)
    patches.append((0x8EE30, "PLT memset -> ldr/br trampoline"))
    # __stack_chk_fail -> brk
    s = place(C.asm("stub_chkfail"), "__stack_chk_fail -> brk trap")
    C.patch_abs_branch(uc, 0x8DDB0, s)
    patches.append((0x8DDB0, "PLT __stack_chk_fail -> trap"))
    # lock / unlock 空操作
    r0 = place(C.asm("stub_ret0"), "normalLock::lock/unlock -> ret 0")
    C.patch_abs_branch(uc, 0x8F860, r0)
    C.patch_abs_branch(uc, 0x92EE0, r0)
    patches.append((0x8F860, "PLT normalLock::lock -> ret"))
    patches.append((0x92EE0, "PLT normalLock::unlock -> ret"))

    # 日志函数（二进制内部直接 bl，不是 PLT）
    log = C.asm("stub_void")
    for a in (0x32B624, 0x32B6B4, 0x33502C):
        uc.mem_write(a, log)
        patches.append((a, "log/subhelper -> ret (直接覆盖函数入口)"))

    # 0x333b0c: 返回 iloc item 数（非 0 才继续走 0x3333a4 分支）
    uc.mem_write(0x333B0C, C.asm("stub_ret1"))
    patches.append((0x333B0C, "iloc item count -> 1"))
    # 0x334358: slot 探针
    uc.mem_write(0x334358, C.asm("stub_slot", {"VALID_SLOTS": valid_slots}, rebuild=True))
    patches.append((0x334358, "slot probe -> 0 for slot<%d" % valid_slots))
    # 0x3333a4: extent 取值
    if real_extent:
        n_items = count if not real_count else refcount
        iloc = C.OBJ_BASE + 0x20000
        blob = bytearray(16)
        blob[0x00:0x04] = (16 + 16 * n_items).to_bytes(4, "big")
        blob[0x04:0x08] = b"iloc"
        blob[0x08] = 1                       # version
        blob[0x0c] = 0x44                    # offset_size=4, length_size=4
        blob[0x0d] = 0x00                    # base_offset_size=0, index_size=0
        blob[0x0e:0x10] = (n_items).to_bytes(2, "big")
        items = bytearray()
        for i in range(n_items):
            it = bytearray(16)
            it[0:2] = (i & 0xFFFF).to_bytes(2, "big")            # item_ID
            it[8:12] = (0xAA000000 + i).to_bytes(4, "big")      # extent offset
            it[12:16] = (0xBB000000 + i).to_bytes(4, "big")     # extent length
            items += it
        uc.mem_write(iloc, bytes(blob) + bytes(items))
        obj = bytearray(uc.mem_read(C.OBJ_BASE, 0x400))
        obj[0x180:0x188] = iloc.to_bytes(8, "little")
        uc.mem_write(C.OBJ_BASE, bytes(obj))
        patches.append((0x3333A4, "未替换：真实 getExtent 执行，iloc@%#x (%d items)" % (iloc, n_items)))
    else:
        uc.mem_write(0x3333A4, C.asm("stub_extent"))
        patches.append((0x3333A4, "getExtent -> offset=0x10000000+idx*0x10, len=0x20000000+idx"))
    # 0x331234: count
    if real_count:
        # 真实 parser 跑起来：伪造 iref/dimg。
        #   obj+0x160 -> iref blob; iref[0..3]=BE total size; iref[8]=fullbox version(0)
        #   iref+0xc: BE size / 'dimg' / from_id(u16) / refcount(u16)
        blob = bytearray(0x40)
        blob[0x00:0x04] = (28).to_bytes(4, "big")       # iref box size
        blob[0x04:0x08] = b"iref"
        blob[0x08:0x0c] = (0).to_bytes(4, "big")        # version=0, flags=0
        blob[0x0c:0x10] = (16).to_bytes(4, "big")       # dimg box size
        blob[0x10:0x14] = b"dimg"
        blob[0x14:0x16] = (1).to_bytes(2, "big")        # from_item_ID
        blob[0x16:0x18] = (refcount & 0xFFFF).to_bytes(2, "big")  # reference_count
        blob[0x18:0x1a] = (0).to_bytes(2, "big")        # 0x331234 写回 [x1] 的索引起点 -> 0
        iref = C.OBJ_BASE + 0x1000
        uc.mem_write(iref, bytes(blob))
        # 伪造 HEIFCoreIC：+0x160 = iref 指针, +0x198 = 尺寸上限
        obj = bytearray(uc.mem_read(C.OBJ_BASE, 0x400))   # read-modify-write, 不覆盖其他字段
        obj[0x160:0x168] = iref.to_bytes(8, "little")
        obj[0x198:0x19C] = (0x7FFFFFFF).to_bytes(4, "little")
        uc.mem_write(C.OBJ_BASE, bytes(obj))
        patches.append((0x331234, "未替换：真实 getGridComponentNum 执行，iref@%#x" % iref))
        patches.append((C.OBJ_BASE + 0x160, "fake HEIFCoreIC.iref -> %#x" % iref))
    else:
        uc.mem_write(0x331234, C.asm("stub_count", {"CNT": count & 0xFFFF}, rebuild=True))
        patches.append((0x331234, "count source -> %d (0x%x)" % (count & 0xFFFF, count & 0xFFFF)))

    # --- stack-chk guard ----------------------------------------------
    uc.mem_write(0x4275E8, C.GUARD_ADDR.to_bytes(8, "little"))
    uc.mem_write(C.GUARD_ADDR, GUARD_VALUE.to_bytes(8, "little"))
    patches.append((0x4275E8, "GOT __stack_chk_guard -> %#x" % C.GUARD_ADDR))

    # --- caller frame emulation ---------------------------------------
    span = 0x400
    uc.mem_write(a2, bytes([FILL_HEAD]) * span)
    uc.mem_write(a2 + CANARY_OFF, CANARY_SENTINEL)          # 8B canary 哨兵
    uc.mem_write(a2 + CANARY_OFF + 8, b"\x11" * 0x100)      # canary 之后(saved x29/x30..) 标记

    # --- execute -------------------------------------------------------
    wl = C.WriteLog(uc, a2, a2 + 0x200000)
    intr = {"hit": False, "intno": None}

    def on_intr(uc_, intno, ud):
        intr["hit"] = True
        intr["intno"] = intno
        uc_.emu_stop()
        return True

    uc.hook_add(UC_HOOK_INTR, on_intr)

    uc.reg_write(UC_ARM64_REG_SP, a2 - 0x400)
    uc.reg_write(UC_ARM64_REG_X0, C.OBJ_BASE)
    uc.reg_write(UC_ARM64_REG_X1, 0)
    uc.reg_write(UC_ARM64_REG_X2, a2)
    uc.reg_write(UC_ARM64_REG_LR, C.SENTINEL)

    error = None
    pc_end = None
    try:
        uc.emu_start(ENTRY, C.SENTINEL, count=max_insns)
    except UcError as e:
        error = str(e)
    pc_end = uc.reg_read(UC_ARM64_REG_PC)
    w0 = uc.reg_read(UC_ARM64_REG_X0) & 0xFFFFFFFF

    # --- analyse -------------------------------------------------------
    summ = wl.summary(a2)
    memset_pc = 0x60000004        # 我们自己的 memset trampoline 里的 strb
    ev_nomemset = [e for e in wl.events if e[3] != memset_pc]
    summ_nomemset = wl.summary(a2, ev_nomemset)
    loop_pcs = {0x334684, 0x334718, 0x334728}   # str w25,[x3],#4 / str w0,[x3] / stur w0,[x3,#-8]
    ev_loop = [e for e in wl.events if e[3] in loop_pcs]
    summ_loop = wl.summary(a2, ev_loop)
    dump = bytes(uc.mem_read(a2, 0x400))
    canary_after = dump[CANARY_OFF:CANARY_OFF + 8]
    post = dump[CANARY_OFF + 8:CANARY_OFF + 8 + 0x100]
    a2_count_field = int.from_bytes(dump[0:4], "little")
    entries = []
    n_entries = count if not real_count else a2_count_field
    for i in range(min(n_entries, 64)):
        off = COUNT_FIELD + STRIDE * i
        if off + 8 > 0x400:
            break
        entries.append({
            "i": i,
            "at": off,
            "offset": int.from_bytes(dump[off:off + 4], "little"),
            "length": int.from_bytes(dump[off + 4:off + 8], "little"),
            "expect_offset": ((0xAA000000 + i) if real_extent else (0x10000000 + (i << 4))) & 0xFFFFFFFF,
            "expect_length": ((0xBB000000 + i) if real_extent else (0x20000000 + i)) & 0xFFFFFFFF,
        })
    # 命中判定
    hit_canary = [e for e in wl.events
                  if e[0] < a2 + CANARY_OFF + 8 and e[0] + e[1] > a2 + CANARY_OFF]
    first_hit_pc = None
    if hit_canary:
        first_hit_pc = hit_canary[0][3]
    counts_by_pc = {}
    for a, s, v, pc in wl.events:
        counts_by_pc[pc] = counts_by_pc.get(pc, 0) + 1

    result = {
        "entry": hex(ENTRY),
        "count": count,
        "real_count_parser": real_count,
        "refcount_field": ("0x%04x" % refcount) if real_count else None,
        "real_extent_parser": real_extent,
        "effective_count_stored": a2_count_field,
        "valid_slots": valid_slots,
        "a2": hex(a2),
        "return_w0": w0,
        "returned_normally": (pc_end == C.SENTINEL),
        "stack_chk_fail_trap": intr["hit"],
        "emu_error": error,
        "insn_stopped_early": (pc_end not in (C.SENTINEL,) and not intr["hit"] and error is None),
        "writes": summ,
        "writes_excluding_memset": summ_nomemset,
        "writes_loop_only": summ_loop,
        "store_pc_histogram": {hex(k): v for k, v in sorted(counts_by_pc.items())},
        "canary_offset": CANARY_OFF,
        "canary_hit": bool(hit_canary),
        "canary_first_hit_pc": hex(first_hit_pc) if first_hit_pc else None,
        "canary_bytes_before": CANARY_SENTINEL.hex(),
        "canary_bytes_after": canary_after.hex(),
        "a2_hexdump": C.hexdump(uc, a2, 0x220),
        "post_canary_untouched": post == b"\x11" * 0x100,
        "buffer_head": {"count_stored": int.from_bytes(dump[0:4], "little")},
        "entries": entries,
        "patches": [{"addr": hex(a), "what": w} for a, w in patches],
        "segs": segs,
    }
    if verbose:
        print(C.hexdump(uc, a2, 0x220))
    return result


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lib", default="/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so")
    ap.add_argument("--count", type=lambda x: int(x, 0), required=True)
    ap.add_argument("--slots", type=int, default=1)
    ap.add_argument("--a2", type=lambda x: int(x, 0), default=C.STACK_BASE + 0x100000)
    ap.add_argument("--max-insns", type=int, default=50_000_000)
    ap.add_argument("--json", default=None)
    ap.add_argument("--dump", action="store_true")
    ap.add_argument("--real-count", action="store_true",
                    help="不替换 0x331234，用伪造 iref blob 跑真实 parser")
    ap.add_argument("--real-extent", action="store_true",
                    help="不替换 0x3333a4，用伪造 iloc blob 跑真实 parser")
    ap.add_argument("--refcount", type=lambda x: int(x, 0), default=0x27)
    args = ap.parse_args()
    r = run(args.lib, args.count, args.slots, args.a2, args.max_insns, args.dump,
            real_count=args.real_count, refcount=args.refcount,
            real_extent=args.real_extent)
    out = json.dumps(r, indent=2, ensure_ascii=False)
    if args.json:
        with open(args.json, "w") as f:
            f.write(out + "\n")
    print(json.dumps({k: r[k] for k in
                      ("count", "real_count_parser", "effective_count_stored", "return_w0",
                       "returned_normally", "stack_chk_fail_trap",
                       "emu_error", "writes", "canary_hit", "canary_offset",
                       "canary_bytes_after", "canary_first_hit_pc")}, indent=2))


if __name__ == "__main__":
    main()
