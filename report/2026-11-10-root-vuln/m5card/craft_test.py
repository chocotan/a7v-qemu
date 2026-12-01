#!/usr/bin/env python3
"""构造单电影记录 DB 并在 harness 里跑真 Select：
   record[0]=2(type), record[7]=0x04(contentType movie), record[6]|=8(0x722 gate)
   u16@0x50 → string idx of main path (0xd1)
   u16@0x52 → string idx of write string (0x1d8)
   0x5c bit0/bit1 = 对应 flag"""
import sys, struct, json
sys.path.insert(0, '.')
import harness as H
import gen_db
from unicorn import *
from unicorn import UcError
from unicorn.arm64_const import *

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
SEL = 0x1ef6f0

MAIN = b"/PRIVATE/M4ROOT/CLIP/C0062.MP4"
WRITE_STR = b"/\x98\x25\x65\xf7\x7f"     # 剥掉 A: 后剩余 6B

def build(recsize, count, str_main_idx, str_write_idx, rec_idx=1):
    img = bytearray(gen_db.FILESIZE)
    img[0:16] = gen_db.MAGIC
    img[0x28:0x2a] = (1).to_bytes(2,'little')
    img[0x2c:0x30] = gen_db.FILESIZE.to_bytes(4,'little')
    img[0x30:0x34] = recsize.to_bytes(4,'little')
    img[0x34:0x38] = (0x9e).to_bytes(4,'little')   # payloadsize（真机值）
    img[0x38:0x3c] = (0x94).to_bytes(4,'little')
    img[0x3c:0x40] = (0x94).to_bytes(4,'little')
    img[0x40:0x44] = (0x92).to_bytes(4,'little')
    img[0x44:0x48] = count.to_bytes(4,'little')
    # 位图：rec_idx 与两个 string idx 置位
    used = {rec_idx, str_main_idx, str_write_idx, 0}
    for i in used:
        img[0x4000 + (i>>3)] |= 1 << (i&7)
    def put_rec(idx, rtype, data, nxt=0xffffffff, extra=b''):
        off = 0x10000 + idx*recsize
        img[off] = rtype & 0xf
        img[off+4:off+8] = nxt.to_bytes(4,'little')
        ln = len(data)
        img[off+8:off+10] = ((ln<<1)|1).to_bytes(2,'little')
        img[off+10:off+10+ln] = data
        img[off+10+ln:off+10+ln+len(extra)] = extra
        ck = gen_db.calc_checksum(img, off, 0x9e) % gen_db.MOD_REC
        img[off+0x9e:off+0xa0] = ck.to_bytes(2,'little')
        return off
    # string 0 = 空（惯例）
    put_rec(0, 1, b'')
    put_rec(str_main_idx, 1, MAIN)
    put_rec(str_write_idx, 1, WRITE_STR)
    # 电影主记录
    off = 0x10000 + rec_idx*recsize
    rec = bytearray(0xa0)
    rec[0] = 2
    rec[4:8] = (0xffffffff).to_bytes(4,'little')
    rec[6] = 0x08          # bit3 → 0x722 = 1；byte6 同时是 next 的高字节——注意 next 用 0xffffffff 冲突！
    # ↑ record[6]/[7] 属于 next u32 —— 需 next 的高两字节 = 0x04 08
    rec[4:8] = (0x0408ffff).to_bytes(4,'little')   # byte7=0x04(contentType=4), byte6=0x08(0x722)
    rec[8:10] = ((0x51)<<1 | 1).to_bytes(2,'little')  # len=0x51 同真机
    # 路径索引：u16@0x50=main, u16@0x52=write；flag byte 0x5c bit0/bit1
    struct.pack_into('<H', rec, 0x50, str_main_idx)
    struct.pack_into('<H', rec, 0x52, str_write_idx)
    rec[0x5c] = 0x00       # 0x5c bit0-3 = 各索引的第17位，不是独立 flag；全 0 = 索引取 u16 原值
    img[off:off+0xa0] = rec
    ck = gen_db.calc_checksum(img, off, 0x9e) % gen_db.MOD_REC
    img[off+0x9e:off+0xa0] = ck.to_bytes(2,'little')
    # 校验和
    for i in range(15):
        v = gen_db.calc_checksum(img, 0x4000+i*0x400, 0x400) % gen_db.MOD_HDR
        img[0x7c00+4*i:0x7c04+4*i] = v.to_bytes(4,'little')
    for cko, start, length in ((0x3FFC,0,0x3FFC),(0x7FFC,0x7C40,0x3BC),(0xBFFC,0x8000,0x3FFC),(0xFFFC,0xC000,0x3FFC)):
        v = gen_db.calc_checksum(img, start, length) % gen_db.MOD_HDR
        img[cko:cko+4] = v.to_bytes(4,'little')
    return bytes(img)

img = build(recsize=0xa0, count=0x100, str_main_idx=2, str_write_idx=3, rec_idx=1)
open('craft_test.bin','wb').write(img)

uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
H.load_elf(uc, LIB)
und, n = H.apply_elf_relocs(uc, LIB)
stubs = H.Stubs()
heap_ptr = H.setup_common(uc, stubs, img, card_image=False)
impl = {"strnlen": stubs.get("strnlen"), "strncpy": stubs.get("strncpy"),
    "memset": stubs.get("memset"), "memcmp": stubs.get("memcmp"),
    "__strncpy_chk": stubs.get("strncpy_chk"), "__stack_chk_fail": stubs.get("brk"),
    "malloc": stubs.get("malloc", heap=heap_ptr), "_Znwm": stubs.get("malloc", heap=heap_ptr),
    "_Znam": stubs.get("malloc", heap=heap_ptr), "realloc": stubs.get("ret0"), "free": stubs.get("ret0"),
    "pthread_mutex_lock": stubs.get("ret0"), "pthread_mutex_unlock": stubs.get("ret0"),
    "pthread_rwlock_rdlock": stubs.get("ret0"), "pthread_rwlock_unlock": stubs.get("ret0")}
for slot,name in und.items():
    if name in impl: uc.mem_write(slot, impl[name].to_bytes(8,"little"))
uc.mem_write(0x1e8a70, stubs.code("ret"))
stubs.flush(uc)
uc.mem_write(0x4e77a8+4, (3).to_bytes(4,'little'))
uc.mem_write(0x4e77bc + 1*0x80, b"A")

RI = H.HEAP + 0x100000
uc.mem_write(RI, b'\xCC'*0xc00)
uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
uc.reg_write(UC_ARM64_REG_X29, 0)
uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
uc.reg_write(UC_ARM64_REG_X0, 0xffffffff)
uc.reg_write(UC_ARM64_REG_X1, 0x41000000 | 1)
uc.reg_write(UC_ARM64_REG_X2, RI)
uc.reg_write(UC_ARM64_REG_X3, 0)
def hook2(uc, addr, size, ud):
    if addr == 0x1ee7f8:  # ldrb w0,[x20,#7]
        b7 = uc.mem_read(uc.reg_read(UC_ARM64_REG_X20)+7,1)[0]
        print("  [x20+7]=",hex(b7)," contentType=",hex(b7&0xf), " recaddr=",hex(uc.reg_read(UC_ARM64_REG_X20)))
    if addr == 0x1ee814: print("  HIT 0x406 site")
    if addr == 0x1ee824: print("  ENTER movie branch")
uc.hook_add(UC_HOOK_CODE, hook2)
err=None
try: uc.emu_start(SEL, H.SENTINEL, count=8_000_000)
except UcError as e: err=str(e)
rc = uc.reg_read(UC_ARM64_REG_X0)
ri = bytes(uc.mem_read(RI, 0xc00))
print("Select rc =", hex(rc), err or "")
print("0x722=%d 0xd0=%d 0x1d7=%d 0x2de=%d 0x3e5=%d" % (ri[0x722],ri[0xd0],ri[0x1d7],ri[0x2de],ri[0x3e5]))
print("0xd1 =", ri[0xd1:0xd1+40].split(b'\0')[0])
print("0x1d8=", ri[0x1d8:0x1d8+40].split(b'\0')[0])
