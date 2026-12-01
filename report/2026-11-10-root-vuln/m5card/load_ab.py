#!/usr/bin/env python3
"""A/B: sidb::Load 真跑 v1(final_test.bin) vs v3(DATABASE.BIN), 对比返回码与关卡轨迹。"""
import sys, struct
sys.path.insert(0, '.')
import harness as H
from unicorn import *
from unicorn.arm64_const import *

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"

def run_load(img_path):
    db = open(img_path, 'rb').read()
    uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    H.load_elf(uc, LIB)
    und, _ = H.apply_elf_relocs(uc, LIB)
    stubs = H.Stubs()
    heap_ptr = H.setup_common(uc, stubs, db)          # POOL + CARD 都放镜像
    fsys_pos = H.HEAP + 0x100
    uc.mem_write(fsys_pos, (0).to_bytes(8, "little"))
    impl = {
        "__strncpy_chk": stubs.get("strncpy_chk"), "strncpy": stubs.get("strncpy"),
        "strnlen": stubs.get("strnlen"), "memset": stubs.get("memset"),
        "memcmp": stubs.get("memcmp"), "__stack_chk_fail": stubs.get("brk"),
        "malloc": stubs.get("malloc", heap=heap_ptr), "_Znwm": stubs.get("malloc", heap=heap_ptr),
        "_Znam": stubs.get("malloc", heap=heap_ptr), "realloc": stubs.get("ret0"), "free": stubs.get("ret0"),
        "Fsys_FindFirst": stubs.get("fsys_findfirst"), "Fsys_Open": stubs.get("fsys_open"),
        "Fsys_Close": stubs.get("fsys_close"), "Fsys_Read": H.PYTRAP,
        "Fsys_Seek": stubs.get("fsys_seek", pos=fsys_pos),
        "pthread_mutex_lock": stubs.get("ret0"), "pthread_mutex_unlock": stubs.get("ret0"),
    }
    for slot, name in sorted(und.items()):
        uc.mem_write(slot, impl[name].to_bytes(8, "little") if name in impl
                     else stubs.get("ret0").to_bytes(8, "little"))
    for a, why in ((0x1E8A70, "日志"), (0x1F0250, "SetFlushAreaHeader"), (0x1F18C4, "SetFlushArea")):
        uc.mem_write(a, stubs.code("ret"))
    stubs.flush(uc)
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
    stubs.flush(uc)

    def fsys_read(u):
        buf = u.reg_read(UC_ARM64_REG_X1); ln = u.reg_read(UC_ARM64_REG_X2)
        pos = int.from_bytes(bytes(u.mem_read(fsys_pos, 8)), "little")
        n = max(0, min(ln, len(db) - pos))
        if n:
            u.mem_write(buf, db[pos:pos + n])
        u.mem_write(fsys_pos, (pos + n).to_bytes(8, "little"))
        u.reg_write(UC_ARM64_REG_X0, n)
    H.PyCall(uc, H.PYTRAP, fsys_read)

    MSIDCONV = 0x4E77BC
    uc.mem_write(MSIDCONV, b"_")
    uc.mem_write(MSIDCONV + 0x7C, (0x7F4D0001).to_bytes(4, "little"))
    for i in (1, 2, 3):
        uc.mem_write(MSIDCONV + i * 0x80 + 0x7C, (0xFFFFFFFF).to_bytes(4, "little"))

    s1, s2 = H.HEAP + 0x40000, H.HEAP + 0x40040
    H._sso_string(uc, s1, "E:")
    H._sso_string(uc, s2, "/DATABASE.BIN")
    uc.mem_write(H.STACK, bytes(0x100))

    KEYS = {0x20EC58: "memcmp(magic)", 0x20EC70: "hdr校验和", 0x20ED2C: "分块校验和循环",
            0x20ED78: "校验全过→gp_onmem", 0x20EDD0: "位图统计", 0x20EA3C: "记录遍历头",
            0x20F064: "Load返回", 0x20E8EC: "错误路径A", 0x20EBF4: "错误406", 0x20E960: "错误出口",
            0x20E9D4: "记录遍历后", 0x20EAA4: "a4!=0关闭"}
    hits = []
    def _hk(u, a, s, d):
        if a in KEYS: hits.append(KEYS[a])
    uc.hook_add(UC_HOOK_CODE, _hk, begin=0x20E65C, end=0x20F100)

    uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
    uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
    uc.reg_write(UC_ARM64_REG_X0, 1)
    uc.reg_write(UC_ARM64_REG_X1, ord("E"))
    uc.reg_write(UC_ARM64_REG_X2, s1)
    uc.reg_write(UC_ARM64_REG_X3, s2)
    uc.reg_write(UC_ARM64_REG_X4, 0)
    uc.reg_write(UC_ARM64_REG_X5, 0)
    err = None
    try:
        uc.emu_start(H.ENTRY_LOAD, H.SENTINEL, count=60_000_000)
    except UcError as e:
        err = str(e) + " PC=" + hex(uc.reg_read(UC_ARM64_REG_PC))
    rc = uc.reg_read(UC_ARM64_REG_X0) & 0xFFFFFFFF
    dbstat = int.from_bytes(uc.mem_read(0x4e77a8 + 4, 4), 'little')
    return {"rc": hex(rc), "err": err, "dbStatus": dbstat, "hits": hits}

for name, path in (("v1", "final_test.bin"), ("v3", "DATABASE.BIN")):
    r = run_load(path)
    print(f"[{name}] rc={r['rc']} dbStatus={r['dbStatus']} err={r['err']}")
    print(f"     关卡: {r['hits'][:20]}")
