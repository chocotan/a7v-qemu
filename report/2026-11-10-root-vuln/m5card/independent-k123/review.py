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
ranges = [(0xadee0,0xae090),(0xdf038,0xdf350),(0xdf3b8,0xdf590),
          (0xdf840,0xdf8a8),(0xd8f88,0xd9304),(0x210f00,0x2114a8),
          (0x2213e0,0x221938),(0xc1804,0xc18fc),(0xcd29c,0xcd414),
          (0xdfe00,0xdff24),(0x1eb5e8,0x1eb784)]
with open(HERE/'disassembly.txt','w') as out:
    for a,b in ranges:
        out.write(f'\nRANGE {a:x}..{b:x}\n')
        for i in ins:
            if a<=i.address<b:
                extra = names.get(int(i.op_str[1:],16),'') if i.mnemonic in ('bl','b') and i.op_str.startswith('#') else ''
                out.write(f'{i.address:x}: {i.mnemonic} {i.op_str} ; {extra}\n')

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
u.mem_write(RI,b'\xcc'*0x800)
call(0xadee0,[RI]);clear_values=[u.mem_read(RI+o,1)[0] for o in OFFSETS];clear_writes=list(writes);writes.clear()
rc=call(0x1ef6f0,[0xffffffff,0x41000001,RI,0]);assert rc==0
select_values=[u.mem_read(RI+o,1)[0] for o in OFFSETS]
assert clear_values==[0,0,0,0,0]
assert select_values==[1,0,0,0,0]
result={'inputs':{str(p):{'size':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in (LIB,DB)},
        'offsets':[hex(o) for o in OFFSETS], 'clear_values':clear_values,'clear_writes':clear_writes,
        'select_rc':rc,'select_values':select_values,'select_writes':writes.copy(),
        'clip_number':int.from_bytes(u.mem_read(RI+0x1a,2),'little'),'readonly':u.mem_read(RI+0x24,1)[0],
        'externals_called':called,'main_path':cstr(RI+0xd1).decode()}
# Actual instructions in bounded branch tests, replacing only external path formatting.
# This tests w28 latch persistence; it is not a whole PRM4 invocation.
SP=H.STACK+0x80000;NODE=H.HEAP+0x180000
for i in range(31):
    reg=getattr(__import__('unicorn.arm64_const',fromlist=['*']),f'UC_ARM64_REG_X{i}')
    u.reg_write(reg,0)
u.reg_write(UC_ARM64_REG_SP,SP);u.reg_write(UC_ARM64_REG_X23,RI)
u.reg_write(UC_ARM64_REG_X26,NODE);u.mem_write(SP+0x108,struct.pack('<Q',NODE))
u.mem_write(SP+0xa0,struct.pack('<I',0));u.mem_write(NODE+0x5c,b'\0');u.mem_write(SP+0x4d4,b'\0')
probes=[]
# Isolate flag-write and w28 assignments, skipping path string construction.
for mapflag,recflag,initial in [(1,0,0),(0,1,0),(0,0,1),(1,1,1)]:
    u.reg_write(UC_ARM64_REG_X1,RI+0x1d7);u.reg_write(UC_ARM64_REG_X8,RI+0x1d8)
    u.reg_write(UC_ARM64_REG_X0,0);u.reg_write(UC_ARM64_REG_W28,initial)
    u.mem_write(SP+0x98,struct.pack('<I',mapflag));u.mem_write(RI+0x1d7,bytes([recflag]))
    u.reg_write(UC_ARM64_REG_W4,recflag)
    trace=[]
    def bounded(uc,pc,size,data):
        trace.append(hex(pc))
        if pc==0xdf14c:uc.reg_write(UC_ARM64_REG_PC,0xdf250)
        elif pc==0xdf254:uc.emu_stop()
    h=u.hook_add(UC_HOOK_CODE,bounded)
    u.emu_start(0xdf130,0xdf258,count=100)
    u.hook_del(h)
    probes.append({'map':mapflag,'record':recflag,'w28_initial':initial,'w28_final':u.reg_read(UC_ARM64_REG_W28),'trace':trace})
assert [p['w28_final'] for p in probes]==[1,1,1,1]
result['flag_latch_probes']=probes
branches=[]
for w28 in (0,1):
    u.reg_write(UC_ARM64_REG_W28,w28);u.reg_write(UC_ARM64_REG_W0,0)
    trace=[]
    def stop_branch(uc,pc,size,data):
        trace.append(hex(pc))
        if pc in (0xdf2dc,0xdf4dc):uc.emu_stop()
    h=u.hook_add(UC_HOOK_CODE,stop_branch)
    u.emu_start(0xdf284,0xdf8a8,count=100);u.hook_del(h)
    branches.append({'w28':w28,'a2':0,'readonly_equal':True,'trace':trace})
assert branches[0]['trace']==['0xdf284','0xdf2d8','0xdf4dc']
assert branches[1]['trace']==['0xdf284','0xdf2d8','0xdf2dc']
result['branch_probes']=branches
(HERE/'results.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps(result,indent=2))
