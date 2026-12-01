#!/usr/bin/env python3
"""Read original ELF/DB; run clear+Select and bounded PRM4 branch probes only.
No firmware/card writes. Stop at Update call; never execute write-side converter.
Run with PYTHONDONTWRITEBYTECODE=1 and existing Unicorn site-packages on PYTHONPATH.
"""
from pathlib import Path
import hashlib, json, re, struct, sys
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
from elftools.elf.elffile import ELFFile
from unicorn import *
from unicorn.arm64_const import *
HERE = Path(__file__).resolve().parent
CARD = HERE.parent
sys.path.insert(0, str(CARD))
import harness as H
LIB = Path(H.LIB)
DB = CARD / 'DATABASE.BIN'
OFFSETS = [0xd0, 0x1d7, 0x2de, 0x3e5, 0x4ec]
elf = ELFFile(open(LIB, 'rb'))
syms = elf.get_section_by_name('.dynsym')
names = {s['st_value']:s.name for s in syms.iter_symbols() if s['st_value']}
plt = elf.get_section_by_name('.plt')
for k,r in enumerate(elf.get_section_by_name('.rela.plt').iter_relocations()):
    names[plt['sh_addr']+32+16*k] = syms.get_symbol(r['r_info_sym']).name+'@plt'
text = elf.get_section_by_name('.text')
ins = list(Cs(CS_ARCH_ARM64,CS_MODE_ARM).disasm(text.data(),text['sh_addr']))
u = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
H.load_elf(u, str(LIB))
und,_ = H.apply_elf_relocs(u, str(LIB))
for a,n in [(H.TRAMP,0x40000),(H.GUARD,0x1000),(H.HEAP,0x400000),
            (H.STACK,0x100000),(H.POOL,0xa00000),(H.ONMEM,0x40000)]:
    u.mem_map(a,n)
u.mem_write(H.POOL, DB.read_bytes())
u.mem_write(H.S_GP_DB+8,struct.pack('<Q',H.POOL))
u.mem_write(H.S_GP_ONMEM+8,struct.pack('<Q',H.ONMEM))
u.mem_write(H.GOT_CHK_GUARD,struct.pack('<Q',H.GUARD))
u.mem_write(H.GUARD,struct.pack('<Q',H.GUARD_VALUE))
# Existing runner's media mapping aliases; record unique ID is 0x41000001.
for base in (0x4e77bc,0x4a13dc,0x4e3c74):
    u.mem_write(base+0x80,b'A')
    u.mem_write(base+0x80+0x7c,struct.pack('<I',0x7f4d0002))
u.mem_write(0x4e77a8+4,struct.pack('<I',3))
called=[]
heap=[H.HEAP+0x2000]
def cstr(p,maxlen=0x100000):
    ans=bytearray()
    for k in range(maxlen):
        b=u.mem_read(p+k,1)[0]
        if b==0: return bytes(ans)
        ans.append(b)
    return bytes(ans)
def external(uc,pc,size,name):
    x=[uc.reg_read(getattr(__import__('unicorn.arm64_const',fromlist=['*']),f'UC_ARM64_REG_X{k}')) for k in range(8)]
    if name not in called: called.append(name)
    out=x[0]
    if name in ('memcpy','memmove','__memcpy_chk','__memmove_chk'):
        assert x[2]<0x1000000
        uc.mem_write(x[0],bytes(uc.mem_read(x[1],x[2])))
    elif name=='memset':
        assert x[2]<0x1000000
        uc.mem_write(x[0],bytes([x[1]&255])*x[2])
    elif name in ('strncpy','__strncpy_chk'):
        if name=='__strncpy_chk':assert x[2]<=x[3]
        b=cstr(x[1],x[2]);uc.mem_write(x[0],b[:x[2]].ljust(x[2],b'\0'))
    elif name in ('strnlen','strlen'):out=len(cstr(x[0],x[1] if name=='strnlen' else 0x100000))
    elif name in ('memcmp','strcmp','strncmp'):
        a=bytes(uc.mem_read(x[0],x[2])) if name=='memcmp' else cstr(x[0],x[2] if name=='strncmp' else 0x100000)
        b=bytes(uc.mem_read(x[1],x[2])) if name=='memcmp' else cstr(x[1],x[2] if name=='strncmp' else 0x100000)
        out=(a>b)-(a<b)
    elif name=='strstr':
        k=cstr(x[0]).find(cstr(x[1]));out=x[0]+k if k>=0 else 0
    elif name=='__snprintf_chk':
        fmt=cstr(x[4]).decode('ascii');sp=uc.reg_read(UC_ARM64_REG_SP)
        args=x[5:8]+[int.from_bytes(uc.mem_read(sp+8*k,8),'little') for k in range(8)]
        ai=[0]
        def subst(m):
            if m.group()=='%%':return '%'
            v=args[ai[0]];ai[0]+=1
            if m.group().endswith('s'):return cstr(v).decode('latin1')
            return (m.group().replace('u','d') % v)
        b=re.sub(r'%%|%[0-9]*[sdu]',subst,fmt).encode('latin1')
        assert x[1]<=x[3]
        if x[1]:uc.mem_write(x[0],b[:x[1]-1]+b'\0')
        out=len(b)
    elif name in ('malloc','_Znwm','_Znam'):
        out=heap[0];heap[0]=(out+x[0]+15)&~15
        assert heap[0]<H.HEAP+0x400000
    elif name=='free' or name.startswith('pthread_') and name.endswith(('lock','unlock')) or name=='osal_thread_id':out=0
    else: raise RuntimeError(f'unexpected external {name} at LR={uc.reg_read(UC_ARM64_REG_LR):x}')
    uc.reg_write(UC_ARM64_REG_X0,out&((1<<64)-1));uc.reg_write(UC_ARM64_REG_PC,uc.reg_read(UC_ARM64_REG_LR))
for k,(slot,name) in enumerate(und.items()):
    a=H.TRAMP+16*k;u.mem_write(a,b'\xc0\x03\x5f\xd6');u.mem_write(slot,struct.pack('<Q',a))
    u.hook_add(UC_HOOK_CODE,external,name,begin=a,end=a)
def logging(uc,pc,size,data):uc.reg_write(UC_ARM64_REG_PC,uc.reg_read(UC_ARM64_REG_LR))
u.hook_add(UC_HOOK_CODE,logging,begin=0x1e8a70,end=0x1e8a70)
RI=H.HEAP+0x100000
writes=[]
def write_event(uc,access,a,n,value,data):
    if any(a<=RI+o<a+n for o in OFFSETS):
        writes.append({'pc':hex(uc.reg_read(UC_ARM64_REG_PC)),'offset':hex(a-RI),'size':n,'value':hex(value&((1<<(n*8))-1))})
u.hook_add(UC_HOOK_MEM_WRITE,write_event,begin=RI,end=RI+0x728)
def call(a,args):
    u.reg_write(UC_ARM64_REG_SP,H.STACK+0x80000);u.reg_write(UC_ARM64_REG_X29,0);u.reg_write(UC_ARM64_REG_LR,H.SENTINEL)
    for k,v in enumerate(args):u.reg_write(getattr(__import__('unicorn.arm64_const',fromlist=['*']),f'UC_ARM64_REG_X{k}'),v)
    u.emu_start(a,H.SENTINEL,count=8000000)
    assert u.reg_read(UC_ARM64_REG_PC)==H.SENTINEL
    return u.reg_read(UC_ARM64_REG_X0)

call(0xadee0,[RI])
rc=call(0x1ef6f0,[0xffffffff,0x41000001,RI,0]);assert rc==0
print("SELECT",[u.mem_read(RI+o,1)[0] for o in OFFSETS],repr(cstr(RI+0xd1)))
u.mem_write(RI+0x1d7,b"\x01")
u.mem_write(RI+0x1d8,b"A:/PRIVATE/M4ROOT/CLIP/C0062M01.XML\0")
u.mem_write(RI+0x24,b"\0")
# Mirror the existing verify2 geometry in an isolated virtual address mapping, never in firmware or a real card.
R=15187;SLOT=108401;DST=H.POOL+0x10000+(SLOT*R&0xffffffff)+0xc
VBASE=(DST-0x200000)&~0xfff
u.mem_map(VBASE,0x500000)
u.mem_write(DST,b"\xa5"*64)
for a in (0x1f0250,0x1f18c4):
    u.hook_add(UC_HOOK_CODE,logging,begin=a,end=a)
OUT=H.HEAP+0x180000
trace=[]
def observe(uc,pc,size,data):
    if pc in (0x1f25f0,0x1f2878,0x1f2a78,0x1f2248,0x1f2b68,0x1f2dcc):
        x=[uc.reg_read(getattr(__import__('unicorn.arm64_const',fromlist=['*']),f'UC_ARM64_REG_X{k}')) for k in range(8)]
        row={'pc':hex(pc),'lr':hex(uc.reg_read(UC_ARM64_REG_LR)),'args':[hex(v) for v in x]}
        if pc in (0x1f25f0,0x1f2878,0x1f2a78,0x1f2248):row['string']=repr(cstr(x[1],512))
        trace.append(row);print(row,flush=True)
        if pc==0x1f25f0 and x[1]==RI+0xd1:
            uc.emu_stop()
h=u.hook_add(UC_HOOK_CODE,observe)
try:
    call(0x20f900,[1,RI,0,OUT])
except Exception as e:
    print(type(e).__name__,str(e),'PC',hex(u.reg_read(UC_ARM64_REG_PC)),'LR',hex(u.reg_read(UC_ARM64_REG_LR)),flush=True)
print('END PC',hex(u.reg_read(UC_ARM64_REG_PC)))
