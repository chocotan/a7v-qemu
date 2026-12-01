#!/usr/bin/env python3
"""用 M5 真机写的 DATABASE.BIN 跑真实 Select(0xffffffff, idx, recordInfo, 0)。"""
import sys, json, struct
sys.path.insert(0, '.')
import harness as H
from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UcError
from unicorn.arm64_const import *

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
DB  = "/mnt/sd1/PRIVATE/DATABASE/DATABASE.BIN"
SEL = 0x1ef6f0

db = open(DB,'rb').read()
uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
H.load_elf(uc, LIB)
und, n = H.apply_elf_relocs(uc, LIB)
stubs = H.Stubs()
heap_ptr = H.setup_common(uc, stubs, db, card_image=False)

impl = {
    "strnlen": stubs.get("strnlen"), "strncpy": stubs.get("strncpy"),
    "memset": stubs.get("memset"), "memcmp": stubs.get("memcmp"),
    "__strncpy_chk": stubs.get("strncpy_chk"),
    "__stack_chk_fail": stubs.get("brk"),
    "malloc": stubs.get("malloc", heap=heap_ptr),
    "_Znwm": stubs.get("malloc", heap=heap_ptr), "_Znam": stubs.get("malloc", heap=heap_ptr),
    "realloc": stubs.get("ret0"), "free": stubs.get("ret0"),
    "pthread_mutex_lock": stubs.get("ret0"), "pthread_mutex_unlock": stubs.get("ret0"),
    "pthread_rwlock_unlock": stubs.get("ret0"),
    "pthread_rwlock_rdlock": stubs.get("ret0"),
    "?": stubs.get("ret0"),
    "_ZN3mpr6thread6rwLock6rdlockEv": stubs.get("ret0"), "_ZN3mpr6thread6rwLock6unlockEv": stubs.get("ret0"),
}
for slot,name in und.items():
    if name in impl: uc.mem_write(slot, impl[name].to_bytes(8,"little"))
# sidb 日志函数入口 -> ret（绕过 osal_valloc_msg_wait 跨进程依赖）
uc.mem_write(0x1e8a70, stubs.code("ret"))
stubs.flush(uc)
# g_dbStatus[1] = 3（已加载）—— Select 入口 0x1ef88c cmp #3
uc.mem_write(0x4e77a8 + 4, (3).to_bytes(4, "little"))
# mpr::g_msidconv[1].letter = A (项跨 0x80, 首字节=盘符)
uc.mem_write(0x4e77bc + 1*0x80, b"A")

RI = H.HEAP + 0x100000
res={}
for idx in range(18):
    uc.mem_write(RI, b'\xCC'*0xc00)
    uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
    uc.reg_write(UC_ARM64_REG_X29, 0)
    uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
    uc.reg_write(UC_ARM64_REG_X0, 0xffffffff)
    uc.reg_write(UC_ARM64_REG_X1, 0x41000000 | idx)
    uc.reg_write(UC_ARM64_REG_X2, RI)
    uc.reg_write(UC_ARM64_REG_X3, 0)
    err=None
    try: uc.emu_start(SEL, H.SENTINEL, count=8_000_000)
    except UcError as e: err=str(e)
    rc = uc.reg_read(UC_ARM64_REG_X0)
    ri = bytes(uc.mem_read(RI, 0xc00))
    d={}
    if rc==0:
        for name,off,ln in [("type",0,1),("0x26",0x26,1),("0x722",0x722,1),("0x71c",0x71c,1),
              ("0xd0",0xd0,1),("0x1d7",0x1d7,1),("0x2de",0x2de,1),("0x3e5",0x3e5,1)]:
            d[name]=ri[off]
        for name,off in [("0xd1",0xd1),("0x1d8",0x1d8),("0x2df",0x2df),("0x3e6",0x3e6)]:
            raw=ri[off:off+64]; s=raw.split(b'\0')[0]
            d[name]=s[:40].decode('ascii','replace')
    print(f"idx={idx:2d} rc={rc:#x}{' ERR '+err if err else ''} {d if rc==0 else ''}")
    res[idx]={"rc":rc,"err":err,"f":{k:(v if isinstance(v,int) else v) for k,v in d.items()}}
json.dump(res, open('probe_select.json','w'), indent=1, ensure_ascii=False)
