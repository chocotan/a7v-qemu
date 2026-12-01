#!/usr/bin/env python3
"""跑真 repair 入口 RepairM4Inconsistencies(0xd8694)，找我们记录没被 Update 的门。"""
import sys
sys.path.insert(0, '.')
import harness as H
from unicorn import *
from unicorn.arm64_const import *
LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
REPAIR, GETROOTSET, SEL, UPDATE, GETRI = 0xd8694, 0x95090, 0x1ef6f0, 0x210f00, 0x110b3c
CONVW, DELETE = 0x20f900, 0x1f3a9c
img = open('DATABASE.BIN','rb').read()

uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
H.load_elf(uc, LIB)
und,_ = H.apply_elf_relocs(uc, LIB)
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
    uc.mem_write(slot, impl[name].to_bytes(8,"little") if name in impl
                 else stubs.get("ret0").to_bytes(8,"little"))
uc.mem_write(0x1e8a70, stubs.code("ret"))
for a in (0x1F0250, 0x1F18C4): uc.mem_write(a, stubs.code("ret"))
MC = 0x64000000; uc.mem_map(MC, 0x1000, UC_PROT_ALL)
def _mc(u,a,s,d):
    dst=u.reg_read(UC_ARM64_REG_X0); src=u.reg_read(UC_ARM64_REG_X1); n=u.reg_read(UC_ARM64_REG_X2)
    if 0<n<(1<<24): u.mem_write(dst, bytes(u.mem_read(src,n)))
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.hook_add(UC_HOOK_CODE, _mc, begin=MC, end=MC+4)
for slot,name in und.items():
    if name in ("memcpy","__memcpy_chk","memmove","__memmove_chk","strcpy","__strcpy_chk","strcat","__strcat_chk","strncat","__strncat_chk"):
        uc.mem_write(slot, MC.to_bytes(8,"little"))
# --- snprintf 家族：PyCall 真格式化（设备真语义；ret0 桩不写缓冲导致路径推导全垃圾）---
import re as _re
def _snprintf(u, address, size, ud):
    from unicorn.arm64_const import UC_ARM64_REG_X0 as _X0, UC_ARM64_REG_X1 as _X1, UC_ARM64_REG_X2 as _X2, UC_ARM64_REG_X3 as _X3, UC_ARM64_REG_X4 as _X4, UC_ARM64_REG_PC as _P, UC_ARM64_REG_LR as _L
    dst=u.reg_read(_X0)
    if dst == u.reg_read(_X1)+0: pass
    # __snprintf_chk(str, maxlen, flag, slen, fmt, ...) 与 snprintf(str, fmt, ...)
    x1=u.reg_read(_X1); x2=u.reg_read(_X2); x3=u.reg_read(_X3); x4=u.reg_read(_X4)
    # 判定 fmt 在 x1 还是 x4：读两处找 % 
    def rd(p):
        try:
            b=b''
            for i in range(24):
                c=u.mem_read(p+i,1)[0]
                if c==0: break
                b+=bytes([c])
            return b
        except: return b''
    a,b2 = rd(x1), rd(x4)
    fmt = a if b'%' in a else (b2 if b'%' in b2 else (a or b2))
    fmt_s = fmt.decode('ascii','replace')
    args=[x2,x3,x4]
    out=b''; ai=0
    for tok in _re.findall(b'%[-0-9]*[dsuxX%]|%[^%]', fmt):
        t=tok.decode()
        if t=='%%': out+=b'%'; continue
        v=args[ai] if ai<len(args) else 0; ai+=1
        m=_re.match(r'%(-?0?)(\d*)', t)
        w=int(m.group(2)) if m and m.group(2) else 0
        c=t[-1]
        out += (('%0'+str(max(w,0))+'d')%v).encode() if c in 'du' else bytes([v&0xff]) if c=='c' else (('%x'%v).encode())
    u.mem_write(dst, out+b'\0')
    u.reg_write(UC_ARM64_REG_X0, len(out))
    u.reg_write(_P, u.reg_read(_L))
SNP = MC + 0x100
uc.hook_add(UC_HOOK_CODE, _snprintf, begin=SNP, end=SNP+4)
for slot,name in und.items():
    if name in ("snprintf","__snprintf_chk","sprintf","__sprintf_chk","stpncpy","__stpncpy_chk","strncpy_chk"):
        if name not in ("stpncpy","__stpncpy_chk"): uc.mem_write(slot, SNP.to_bytes(8,"little"))
# GetRecordInfo: 设备上真解析 MP4 成功填参数；harness 里 stub ret0（成功、ri 保持 Select 原样）
uc.mem_write(GETRI, stubs.code("ret0"))
stubs.flush(uc)
uc.mem_write(0x4e77a8+4,(3).to_bytes(4,'little'))
uc.mem_write(0x4e77bc+0x80, b"A")
uc.mem_write(0x4e77bc+0x80+0x7c, (0x7f4d0002).to_bytes(4,'little'))  # sidb 表 mediaId（真机实测）
import struct as _s
onmem_tab = _s.unpack('<Q', bytes(uc.mem_read(0x427b30,8)))[0]
print(f"[0x427b30] onmem 表指针 = {onmem_tab:#x}")
for i in range(4):
    p = _s.unpack('<Q', bytes(uc.mem_read(onmem_tab+i*8,8)))[0]
    print(f"  onmem[{i}] = {p:#x}", "byte@idx1 =", hex(bytes(uc.mem_read(p+1*4,1))[0]) if p else "-")
MPR_MSID = 0x4a13dc                                                   # mpr::g_msidconv（repair 用）
uc.mem_write(MPR_MSID+0x80, b"A")
uc.mem_write(MPR_MSID+0x80+0x7c, (0x7f4d0002).to_bytes(4,'little'))
uc.mem_write(0x4e3c74+0x80+0x7c, (0x7f4d0002).to_bytes(4,'little'))  # 第三张 msidconv 表(sub_187830 用)

LOG=[]
def hook(addr, tag, detail=None):
    def _h(u,a,s,d):
        info = detail(u) if detail else ''
        lr = u.reg_read(UC_ARM64_REG_LR)
        LOG.append(f"{tag}{info} ←LR {lr:#x}")
    uc.hook_add(UC_HOOK_CODE, _h, begin=addr, end=addr+4)
hook(GETROOTSET, "GetRootSet", lambda u: f"({u.reg_read(UC_ARM64_REG_X0):#x}, dev={u.reg_read(UC_ARM64_REG_X1):#x}, {u.reg_read(UC_ARM64_REG_X2):#x}, {u.reg_read(UC_ARM64_REG_X3):#x}, x4={u.reg_read(UC_ARM64_REG_X4):#x})")
hook(SEL, "Select", lambda u: f"(id={u.reg_read(UC_ARM64_REG_X1):#x})")
hook(GETRI, "GetRecordInfo", lambda u: f"(slot={u.reg_read(UC_ARM64_REG_X0):#x})")
hook(UPDATE, "Update")
hook(CONVW, "ConvW")
hook(0x1f1d9c, "Delete(real)")
hook(0xeb158, "stillplay")
def _v26(u,a,s,d):
    ri=u.reg_read(UC_ARM64_REG_X1)
    print(f"  [GetRecordInfo 内] ri={ri:#x} ri[0x2de]={u.mem_read(ri+0x2de,1)[0]:#x} ri[0x71c]={int.from_bytes(u.mem_read(ri+0x71c,4),'little'):#x}")
hook(0x187830, "sub_187830")
def _csr(u,a,s,d):
    x1=u.reg_read(UC_ARM64_REG_X1); x2=u.reg_read(UC_ARM64_REG_X2)
    LOG.append("  CreateStringRecord len=%d %r" % (x2, bytes(u.mem_read(x1, min(x2,24)))))
uc.hook_add(UC_HOOK_CODE, _csr, begin=0x1f2248, end=0x1f2248+4)
def _fni(u,a,s,d):
    LOG.append("  FindNextIndex(hint=%d count=%d w0hint=%s)" % (
        int.from_bytes(u.mem_read(H.POOL+0x7c44,4),'little'),
        int.from_bytes(u.mem_read(H.POOL+0x44,4),'little'),
        hex(u.reg_read(UC_ARM64_REG_X1))))
uc.hook_add(UC_HOOK_CODE, _fni, begin=0x1e9cd0, end=0x1e9cd0+4)
def _fnr(u,a,s,d):
    LOG.append("  FindNextIndex RET=%#x" % u.reg_read(UC_ARM64_REG_X0))
uc.hook_add(UC_HOOK_CODE, _fnr, begin=0x1f2c14, end=0x1f2c14+4)
hook(0x1f2b68, "CreateBinaryRecord", lambda u: f" (len={u.reg_read(UC_ARM64_REG_X2)})")
hook(0x1e9cd0, "FindNextIndex")
hook(0x1f2a78, "sub_1f2a78", lambda u: f" (field={u.reg_read(UC_ARM64_REG_X1)-0x63000000-0x100000 if 0x63100000<=u.reg_read(UC_ARM64_REG_X1)<0x64000000 else hex(u.reg_read(UC_ARM64_REG_X1))})")
uc.hook_add(UC_HOOK_CODE, _v26, begin=0x110b40, end=0x110b40+4)
def _gsr(u,a,s,d):
    print(f"  [GetSlotID ret] w0={u.reg_read(UC_ARM64_REG_X0):#x}")
uc.hook_add(UC_HOOK_CODE, _gsr, begin=0x20e12c, end=0x20e12c+4)
def _db(u,a,s,d):
    from unicorn.arm64_const import UC_ARM64_REG_X27 as _27
    w27=u.reg_read(_27)
    print(f"  [status check] w27={w27:#x} g_dbStatus[w27]={int.from_bytes(u.mem_read(0x4e77a8+w27*4,4),'little'):#x}")
uc.hook_add(UC_HOOK_CODE, _db, begin=0x20e178, end=0x20e178+4)
def _ct(u,a,s,d):
    x1=u.reg_read(UC_ARM64_REG_X1); x4=u.reg_read(UC_ARM64_REG_X4)
    # 设备真值修正：type5 静态列表=[2,3]（0x20e20c case），harness 堆踩 bug 修复
    if x4-x1==8:
        u.mem_write(x1,(2).to_bytes(4,"little")+(3).to_bytes(4,"little"))
    lst=[]
    p=x1
    while p<x4 and len(lst)<8:
        lst.append(int.from_bytes(u.mem_read(p,4),'little')); p+=4
    print(f"  [ctype check] rec7={u.mem_read(x2:=u.reg_read(UC_ARM64_REG_X2)+7,1)[0]:#x} list@{x1:#x}..{x4:#x} = {lst}")
uc.hook_add(UC_HOOK_CODE, _ct, begin=0x20e2a0, end=0x20e2a0+4)
def _vi(u,a,s,d):
    x0=u.reg_read(UC_ARM64_REG_X0); x1=u.reg_read(UC_ARM64_REG_X1); w2=u.reg_read(UC_ARM64_REG_X2)
    try: src=[int.from_bytes(u.mem_read(x1+4*i,4),'little') for i in range(min(w2,6))]
    except: src='?'
    print(f"  [vec init] dst={x0:#x} src@{x1:#x} n={w2} = {src}")
uc.hook_add(UC_HOOK_CODE, _vi, begin=0x20e104, end=0x20e104+4)

CTR = H.HEAP + 0x200000; OUT = H.HEAP + 0x200100
uc.mem_write(CTR, (0).to_bytes(8,'little')); uc.mem_write(OUT, (0).to_bytes(8,'little'))
v15 = int.from_bytes(uc.mem_read(0x4e77bc+0x80+0x7c,4),'little')
print(f"msidconv[1]+0x7c (v15) = {v15:#x}")

def call(addr,args,tag,count=50_000_000):
    uc.reg_write(UC_ARM64_REG_SP, H.STACK+0x80000); uc.reg_write(UC_ARM64_REG_X29,0)
    uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
    for i,v in enumerate(args): uc.reg_write(UC_ARM64_REG_X0+i, v)
    try:
        uc.emu_start(addr, H.SENTINEL, count=count)
        r=uc.reg_read(UC_ARM64_REG_X0); print(f"{tag}: rc={r:#x}"); return r
    except UcError as e:
        print(f"{tag}: EXC {e} PC={uc.reg_read(UC_ARM64_REG_PC):#x}"); return None

TRACE=[]
RS_LO, RS_HI = 0x20de68, 0x20de68+1452
def _tr(u,a,s,d):
    if RS_LO <= a < RS_HI: TRACE.append(a)
uc.hook_add(UC_HOOK_CODE, _tr)
import struct as _s
p = _s.unpack('<Q', bytes(uc.mem_read(0x428920,8)))[0]
print(f"[0x428920] = {p:#x}   *(p+4) = ", _s.unpack('<I', bytes(uc.mem_read(p+4,4)))[0] if p else "-")
tp = _s.unpack('<Q', bytes(uc.mem_read(0x428d98,8)))[0]
p2 = _s.unpack('<Q', bytes(uc.mem_read(0x427b10,8)))[0]
print(f"[0x427b10] (repair 用) = {p2:#x}", "  entry1.mediaId =",
      hex(_s.unpack('<I', bytes(uc.mem_read(p2+0x80+0x7c,4)))[0]) if p2 else "-")
print(f"[0x428d98] (msidconv 表指针) = {tp:#x}")
if tp:
    for i in range(4):
        mid = _s.unpack('<I', bytes(uc.mem_read(tp+i*0x80+0x7c,4)))[0]
        drv = bytes(uc.mem_read(tp+i*0x80,8))
        print(f"  entry{i}: mediaId={mid:#x} drive_bytes={drv[:4].hex()}")
for slot,nm in ((0x429718,'Select'),(0x42bfe0,'Update'),(0x42da50,'Delete'),(0x42d418,'GetRootSet'),(0x42aa98,'GetRecordInfo'),(0x42a460,'stillplay')):
    import struct as _ss
    v=_ss.unpack('<Q', bytes(uc.mem_read(slot,8)))[0]
    print(f"GOT {slot:#x} {nm} = {v:#x}", "← ret0!" if v in (stubs.get('ret0'),) else "")
# === 武器写验证（同 verify_final）===
R = 16229
DELTA = 0x61de8000; SYSTEM_ADDR = 0x7ff7652598
T_dev = (DELTA + 0x42d4b0 - 1 - 0x10000 - 10) & 0xFFFFFFFF
DST = H.POOL + 0x10000 + T_dev + 10
SP = (DST - R - 0x1000) & ~0xFFF
uc.mem_map(SP, 0x20000, UC_PROT_ALL)
uc.mem_write(SP, bytes([0xA5])*0x20000)
uc.mem_write(DST+1, (0x7ff7612000+0x7e9a4).to_bytes(8,'little'))
SYSP = SYSTEM_ADDR & ~0xFFF
uc.mem_map(SYSP, 0x1000, UC_PROT_ALL)
uc.mem_write(SYSTEM_ADDR, stubs.code("ret0")); stubs.flush(uc)
sys_hits=[]
uc.hook_add(UC_HOOK_CODE, lambda u,a,s,d: sys_hits.append(u.reg_read(UC_ARM64_REG_X0)), begin=SYSTEM_ADDR, end=SYSTEM_ADDR+4)
def _mk(name):
    def _h(u,a,s,d):
        LOG.append("  %s → RET %#x" % (name, u.reg_read(UC_ARM64_REG_X0)))
    return _h
for site,name in ((0x20fb08,'Search@20faec'),(0x20ff68,'Search@20ff64'),(0x2100ec,'Create@2100e8'),
                  (0x2102a4,'Search@2102a0'),(0x2103dc,'Create@2103d8'),(0x210b54,'31b0@210b50'),
                  (0x210b98,'31b0@210b94'),(0x210c28,'Create@210c24'),(0x210af0,'Search@210aec')):
    uc.hook_add(UC_HOOK_CODE, _mk(name), begin=site, end=site+4)
def _dump25f0(u,a,s,d):
    x1=u.reg_read(UC_ARM64_REG_X1)
    try: s1=bytes(u.mem_read(x1,16))
    except: s1=b'?'
    print(f"  [sub_1f25f0 call] ri+0x1d8 = {s1.hex()} {s1!r}")
uc.hook_add(UC_HOOK_CODE, _dump25f0, begin=0x2104cc, end=0x2104cc+4)
def _convwargs(u,a,s,d):
    x1=u.reg_read(UC_ARM64_REG_X1); x0=u.reg_read(UC_ARM64_REG_X0)
    try: s1=bytes(u.mem_read(x1+0x1d8,12))
    except: s1=b'?'
    try: s0=bytes(u.mem_read(x1+0xd1,20)).split(b'\0')[0]
    except: s0=b'?'
    try: alt=bytes(u.mem_read(0x700007f8d0+0x1d8,6)).hex()
    except: alt='?'
    print(f"  [ConvW call] slot={x0} ri={x1:#x} ri[0x1d8]={s1.hex()} ri[0xd1]={s0!r} | buf1[0x1d8]={alt}")
uc.hook_add(UC_HOOK_CODE, _convwargs, begin=0x2111b8, end=0x2111b8+4)
def _aftersel(u,a,s,d):
    x1=u.reg_read(UC_ARM64_REG_X1)  # repair 的 Select(id, ri) 里 ri 是 x2
    ri=u.reg_read(UC_ARM64_REG_X2)
    try:
        s1=bytes(u.mem_read(ri+0x1d8,8)); s0=bytes(u.mem_read(ri+0xd1,16)).split(b'\0')[0]
        print(f"  [Select 后] ri={ri:#x} 0x1d8={s1.hex()} 0xd1={s0!r} rc={u.reg_read(UC_ARM64_REG_X0):#x}")
    except Exception as ex: print("  [Select 后] err", ex)
uc.hook_add(UC_HOOK_CODE, _aftersel, begin=0xd879c, end=0xd879c+4)
def _restore(u,a,s,d):
    x3=u.reg_read(UC_ARM64_REG_X3); x2=u.reg_read(UC_ARM64_REG_X2); x4=u.reg_read(UC_ARM64_REG_X4)
    try: rec=bytes(u.mem_read(x3,0x60))
    except: rec=b'?'
    import struct as _ss
    print(f"  [restore] idx={x2} ri={x4:#x} rec[0:8]={rec[:8].hex()} rec[0x50:0x60]={rec[0x50:0x60].hex()} links=({_ss.unpack_from('<H',rec,0x50)[0]},{_ss.unpack_from('<H',rec,0x52)[0]})")
uc.hook_add(UC_HOOK_CODE, _restore, begin=0x1ee6b4, end=0x1ee6b4+4)
RI_ADDR=[0x700007f0c0, 0x700007f8d0]
def _wm(u,access,addr,size,value,d):
    for i,base in enumerate(RI_ADDR):
        if base+0x1d8 <= addr < base+0x1e4:
            LOG.append(f"  [0x1d8 W buf{i}] pc={u.reg_read(UC_ARM64_REG_PC):#x} val={bytes(u.mem_read(a,6)).hex()}")
uc.hook_add(UC_HOOK_MEM_WRITE, _wm)
def _bad(u, access, address, size, value, ud):
    print(f"  [UNMAPPED WRITE] addr={address:#x} size={size} value={value:#x} pc={u.reg_read(UC_ARM64_REG_PC):#x} lr={u.reg_read(UC_ARM64_REG_LR):#x} x0={u.reg_read(UC_ARM64_REG_X0):#x} x1={u.reg_read(UC_ARM64_REG_X1):#x} x2={u.reg_read(UC_ARM64_REG_X2):#x}")
    return False
uc.hook_add(UC_HOOK_MEM_UNMAPPED, _bad)
def _w24(u,a,s,d):
    LOG.append("  [w24 branch] w24=%#x (非零→create链)" % u.reg_read(UC_ARM64_REG_X24))
uc.hook_add(UC_HOOK_CODE, _w24, begin=0x210404, end=0x210404+4)
def _s1f2(u,a,s,d):
    x1=u.reg_read(UC_ARM64_REG_X1)
    try: s1=bytes(u.mem_read(x1,10))
    except: s1=b'?'
    LOG.append("  [sub_1f2a78] field=%s" % (s1,))
uc.hook_add(UC_HOOK_CODE, _s1f2, begin=0x1f2a78, end=0x1f2a78+4)
def _u618(u,a,s,d):
    x20=u.reg_read(UC_ARM64_REG_X20)
    try: v=bytes(u.mem_read(x20+0x618,16))
    except: v=b'?'
    LOG.append("  [ConvW 0x618区] a1+0x618=%s | repair_ri+0x618=%s" % (
        v.hex(), bytes(u.mem_read(0x700007f8d0+0x618,8)).hex()))
uc.hook_add(UC_HOOK_CODE, _u618, begin=0x2102cc, end=0x2102cc+4)
def _umid(u,a,s,d):
    LOG.append("  [RestorateUMID/Array?] bl 进入 %s" % hex(u.reg_read(UC_ARM64_REG_X1) or 0))
RTRACE=[]
uc.hook_add(UC_HOOK_CODE, lambda u,a,s,d: RTRACE.append(a), begin=0x1ee6b4, end=0x1ef6b4)
def _rtp(u,a,s,d):
    print(f"  [restore trace] {len(RTRACE)} insns, tail:", [hex(x) for x in RTRACE[-6:]])
uc.hook_add(UC_HOOK_CODE, _rtp, begin=0x1ef6b4, end=0x1ef6b4+4)
def _lnk(u,a,s,d):
    x20=u.reg_read(UC_ARM64_REG_X20)
    import struct as _s2
    LOG.append("  [link检查] rec=%#x u16@0x5a=%d rec[0x5c]=%#x" % (x20, _s2.unpack('<H', bytes(u.mem_read(x20+0x5a,2)))[0], u.mem_read(x20+0x5c,1)[0]))
uc.hook_add(UC_HOOK_CODE, _lnk, begin=0x1ef488, end=0x1ef488+4)
def _arr(u,a,s,d): LOG.append("  [RestorateArrayBinaryRecord 进入]")
uc.hook_add(UC_HOOK_CODE, _arr, begin=0x1ef644, end=0x1ef644+4)
def _arrret(u,a,s,d): LOG.append("  [ArrayBinary RET=%#x]" % u.reg_read(UC_ARM64_REG_X0))
uc.hook_add(UC_HOOK_CODE, _arrret, begin=0x1ef648, end=0x1ef648+4)
def _um(u,a,s,d): LOG.append("  [RestorateUMID 进入]")
uc.hook_add(UC_HOOK_CODE, _um, begin=0x1ef65c, end=0x1ef65c+4)
def _umret(u,a,s,d): LOG.append("  [UMID RET=%#x]" % u.reg_read(UC_ARM64_REG_X0))
uc.hook_add(UC_HOOK_CODE, _umret, begin=0x1ef660, end=0x1ef660+4)
UMDST=[]
def _umbody(u,a,s,d):
    x0=u.reg_read(UC_ARM64_REG_X0); x2=u.reg_read(UC_ARM64_REG_X2)
    UMDST.append(x0)
    LOG.append("  [UMID真身] dst=%#x src=%#x mode=%d" % (x0, x2, u.reg_read(UC_ARM64_REG_X3)))
uc.hook_add(UC_HOOK_CODE, _umbody, begin=0x1ee5fc, end=0x1ee5fc+4)
def _umdone(u,a,s,d):
    for p in UMDST[-1:]:
        try: LOG.append("  [UMID真身 RET=%#x] dst内容=%s" % (u.reg_read(UC_ARM64_REG_X0), bytes(u.mem_read(p,0x18)).hex()))
        except: pass
uc.hook_add(UC_HOOK_CODE, _umdone, begin=0x1ee650, end=0x1ee650+4)
CTRACE=[]
uc.hook_add(UC_HOOK_CODE, lambda u,a,s,d: CTRACE.append(a), begin=0x20f900, end=0x211500)
import struct as _s3
print("GOT 0x42a040 (RestorateUMID) =", hex(_s3.unpack('<Q', bytes(uc.mem_read(0x42a040,8)))[0]),
      " GOT 0x42d728 =", hex(_s3.unpack('<Q', bytes(uc.mem_read(0x42d728,8)))[0]))
LOG.clear()
r = call(REPAIR, (1, 0, CTR, OUT), "RepairM4Inconsistencies", count=5_000_000)
print(f"GetRootSet trace: {len(TRACE)} insns")
print(" ".join(hex(a) for a in TRACE))
print("counter =", int.from_bytes(uc.mem_read(CTR,8),'little'))
# ConvW 内部 trace：找 label_210018 (0x210018) 前的最后 10 条
idxs = [i for i,a in enumerate(CTRACE) if a==0x210018]
if idxs:
    k = idxs[0]
    print("ConvW 转向错误路径前的指令:", [hex(a) for a in CTRACE[max(0,k-10):k]])
else:
    print("未经过 0x210018; ConvW tail:", [hex(a) for a in CTRACE[-12:]])
off = DST - SP
page = bytes(uc.mem_read(SP, 0x20000))
slot = int.from_bytes(page[off+1:off+9],'little')
print(f"\n=== 武器写验证 ===")
print(f"strnlen@got 槽 = {slot:#x}  (system = {SYSTEM_ADDR:#x})", "✓ 命中" if slot==SYSTEM_ADDR else "✗")
good=[h for h in sys_hits if h]
if good:
    arg = bytes(uc.mem_read(good[0], 140)).split(b'\0')[0]
    print("system arg:", arg.decode('ascii','replace'))
print("RESULT:", "FULL CHAIN VIA REPAIR ENTRY ✓✓✓" if slot==SYSTEM_ADDR else "INCOMPLETE")
print("restore trace:", len(RTRACE), "tail:", [hex(x) for x in RTRACE[-8:]])

print(f"--- call log ({len(LOG)}) ---")
for l in LOG[:60]: print(" ", l)
