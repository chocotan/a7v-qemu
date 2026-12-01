#!/usr/bin/env python3
"""用 M5 真机写的 DATABASE.BIN 跑真实 Select：
   1) 全部 18 条记录 Select 一遍，找出哪些成功、recordInfo 填了什么；
   2) 用成功的电影记录确认解析器偏移/字段含义。"""
import sys, json, struct
sys.path.insert(0, '.')
from harness import *   # 常量 + load_elf + Stubs + hooks

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
DB  = "/mnt/sd1/PRIVATE/DATABASE/DATABASE.BIN"

uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
load_elf(uc, LIB)
stubs = Stubs()
setup_common(uc, stubs, open(DB,'rb').read(), card_image=False)

RECORDINFO = HEAP + 0x100000   # recordInfo 0xc00+ 大缓冲
uc.mem_write(RECORDINFO, b'\xCC'*0xc00)

# Select@plt 符号直接按导出名取
sel = 0x1ef6f0
res = {}
for idx in range(18):
    uc.mem_write(RECORDINFO, b'\xCC'*0xc00)
    set_reg(uc, 0, sel, 0xffffffff, idx, RECORDINFO, 0)
    r = run_fn(uc, sel, 2_000_000)
    ri = uc.mem_read(RECORDINFO, 0xc00)
    ok = (r == 0)
    fields = {}
    if ok:
        for name,off,ln in [("type",0,4),("id",4,4),("0x26",0x26,1),("0x722",0x722,1),
                            ("0x71c",0x71c,1),("0xd0",0xd0,1),("0xd1",0xd1,48),
                            ("0x1d7",0x1d7,1),("0x1d8",0x1d8,48),
                            ("0x2de",0x2de,1),("0x2df",0x2df,48),
                            ("0x3e5",0x3e5,1),("0x3e6",0x3e6,48)]:
            v = bytes(ri[off:off+ln])
            fields[name] = v.hex() if ln>4 else int.from_bytes(v,'little')
    res[idx] = {"rc": r, "fields": fields}
    print(idx, "rc=", hex(r), {k:(v if isinstance(v,int) else v[:24]) for k,v in fields.items()} if ok else "")
json.dump(res, open('probe_select_real.json','w'), indent=1)
