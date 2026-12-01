#!/usr/bin/env python3
"""A2: 动态执行 0x32a158 (getFixInfo) 里写 0x33a02c 二级缓冲的循环，量测写几何。

入口选择：0x32a30c —— 循环前的字段装载（count=[x26+0x208]、[x27]、[x27+4]）原指令；
循环体 0x32a344..0x32a430 原指令；出口 0x32a434。
替换点：日志 0x32b624 -> ret（其余依赖是伪造对象字段，不是代码替换）。
调用方 0x33a02c 的栈布局（静态）：a2 = sp+0xb8，memset 0x27c，canary = sp+0x338 -> a2+0x280。
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_INTR, UcError
from unicorn.arm64_const import *

import uc_common as C

ENTRY = 0x32A30C
EXIT = 0x32A434
BUF_LEN = 0x27C
CANARY_OFF = 0x280
COUNT_OFF = 0x208


def run(lib, count, a2, max_insns, record=0):
    uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    segs = C.load_elf(uc, lib)
    C.setup_pages(uc, stack_size=4 * 1024 * 1024)

    patches = []
    r0 = C.asm("stub_ret0")
    uc.mem_write(C.TRAMP_BASE, r0)
    C.patch_abs_branch(uc, 0x8F860, C.TRAMP_BASE)
    C.patch_abs_branch(uc, 0x92EE0, C.TRAMP_BASE)
    patches.append((0x8F860, "PLT normalLock::lock -> ret"))
    patches.append((0x92EE0, "PLT normalLock::unlock -> ret"))
    log = C.asm("stub_void")
    uc.mem_write(0x32B624, log)
    patches.append((0x32B624, "log -> ret (直接覆盖入口)"))
    # __stack_chk_fail 只在这段 fragment 之外出现，保留 PLT 指向 brk
    chk = C.asm("stub_chkfail")
    uc.mem_write(C.TRAMP_BASE + 0x100, chk)
    C.patch_abs_branch(uc, 0x8DDB0, C.TRAMP_BASE + 0x100)
    patches.append((0x8DDB0, "PLT __stack_chk_fail -> brk trap"))
    uc.mem_write(0x4275E8, C.GUARD_ADDR.to_bytes(8, "little"))
    uc.mem_write(C.GUARD_ADDR, (0x1122334455667788).to_bytes(8, "little"))
    patches.append((0x4275E8, "GOT __stack_chk_guard -> %#x" % C.GUARD_ADDR))

    # 伪造 fixInfo 对象：count 在 +0x208，其余填可识别 pattern
    obj = bytearray(0x10000)
    obj[COUNT_OFF:COUNT_OFF + 4] = (count & 0xFFFFFFFF).to_bytes(4, "little")
    for i in range(0, 0x10000, 4):
        obj[i:i + 4] = ((0xA5A50000 + i) & 0xFFFFFFFF).to_bytes(4, "little")
    obj[COUNT_OFF:COUNT_OFF + 4] = (count & 0xFFFFFFFF).to_bytes(4, "little")
    uc.mem_write(C.OBJ_BASE, bytes(obj))

    # 调用方栈缓冲
    uc.mem_write(a2, bytes([0xCC]) * (CANARY_OFF + 0x100))
    sentinel = bytes.fromhex("0123456789abcdef")
    uc.mem_write(a2 + CANARY_OFF, sentinel)
    uc.mem_write(a2 + CANARY_OFF + 8, b"\x11" * 0x100)

    wl = C.WriteLog(uc, a2, a2 + 0x200000)
    intr = {"hit": False}

    def on_intr(u, intno, ud):
        intr["hit"] = True
        u.emu_stop()
        return True

    uc.hook_add(UC_HOOK_INTR, on_intr)

    uc.reg_write(UC_ARM64_REG_SP, a2 - 0x1000)
    rec = a2 + 0x98 * record          # 外层循环 x21 += 0x98
    uc.reg_write(UC_ARM64_REG_X21, rec)
    uc.reg_write(UC_ARM64_REG_X26, C.OBJ_BASE)
    uc.reg_write(UC_ARM64_REG_X27, C.OBJ_BASE)
    uc.reg_write(UC_ARM64_REG_X28, C.OBJ_BASE)
    uc.reg_write(UC_ARM64_REG_X22, C.OBJ_BASE)
    uc.reg_write(UC_ARM64_REG_LR, C.SENTINEL)

    err = None
    try:
        uc.emu_start(ENTRY, EXIT, count=max_insns)
    except UcError as e:
        err = str(e)
    pc_end = uc.reg_read(UC_ARM64_REG_PC)

    dump = bytes(uc.mem_read(a2, 0x500))
    summ = wl.summary(a2)
    canary_after = dump[CANARY_OFF:CANARY_OFF + 8]
    entries = []
    for i in range(min(count, 8)):
        off = 0x10 + 12 * i
        entries.append({"i": i, "at": off,
                        "offset": int.from_bytes(dump[off:off + 4], "little"),
                        "length": int.from_bytes(dump[off + 4:off + 8], "little"),
                        "len2": int.from_bytes(dump[off + 8:off + 12], "little")})
    hit = [e for e in wl.events if e[0] < a2 + CANARY_OFF + 8 and e[0] + e[1] > a2 + CANARY_OFF]
    hist = {}
    for a, s, v, pc in wl.events:
        hist[pc] = hist.get(pc, 0) + 1
    return {
        "entry": hex(ENTRY), "exit": hex(EXIT), "count": count, "a2": hex(a2),
        "record": record, "record_base": hex(rec),
        "reached_exit": pc_end == EXIT, "emu_error": err, "trap": intr["hit"],
        "buffer_len_static": BUF_LEN, "canary_offset": CANARY_OFF,
        "writes": summ, "canary_hit": bool(hit),
        "canary_first_hit_pc": hex(hit[0][3]) if hit else None,
        "canary_bytes_after": canary_after.hex(),
        "a2_hexdump": C.hexdump(uc, a2, 0x2a0),
        "post_canary_untouched": dump[CANARY_OFF + 8:CANARY_OFF + 0x108] == b"\x11" * 0x100,
        "head": {"w4": int.from_bytes(dump[4:8], "little"),
                 "w8": int.from_bytes(dump[8:12], "little"),
                 "w12": int.from_bytes(dump[12:16], "little")},
        "entries": entries,
        "store_pc_histogram": {hex(k): v for k, v in sorted(hist.items())},
        "patches": [{"addr": hex(a), "what": w} for a, w in patches],
        "segs": segs,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lib", default="/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so")
    ap.add_argument("--count", type=lambda x: int(x, 0), required=True)
    ap.add_argument("--a2", type=lambda x: int(x, 0), default=C.STACK_BASE + 0x100000)
    ap.add_argument("--max-insns", type=int, default=200_000_000)
    ap.add_argument("--json", default=None)
    ap.add_argument("--record", type=int, default=0, help="外层 4 条记录中的第几条 (0..3)")
    ap.add_argument("--dump", action="store_true")
    args = ap.parse_args()
    r = run(args.lib, args.count, args.a2, args.max_insns, args.record)
    if args.json:
        with open(args.json, "w") as f:
            json.dump(r, f, indent=2, ensure_ascii=False)
    print(json.dumps({k: r[k] for k in
                      ("count", "record", "reached_exit", "emu_error", "writes", "canary_hit",
                       "canary_offset", "canary_bytes_after", "canary_first_hit_pc",
                       "head", "entries")}, indent=2))


if __name__ == "__main__":
    main()
