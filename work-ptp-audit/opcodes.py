import struct, sys, bisect
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN
from elftools.elf.elffile import ELFFile
path=sys.argv[1]
e=ELFFile(open(path,'rb'))
syms=[]
for sec in ('.dynsym','.symtab'):
    s=e.get_section_by_name(sec)
    if not s: continue
    for sym in s.iter_symbols():
        if sym.name and sym['st_value'] and sym['st_info']['type']=='STT_FUNC':
            syms.append((sym['st_value'],sym['st_size'],sym.name))
syms.sort()
starts=[x[0] for x in syms]
def owner(a):
    i=bisect.bisect_right(starts,a)-1
    if i<0: return '?'
    return syms[i][2]
t=e.get_section_by_name('.text')
code=t.data(); base=t['sh_addr']
md=Cs(CS_ARCH_ARM64,CS_MODE_LITTLE_ENDIAN); md.detail=False
hits=[]
for ins in md.disasm(code, base):
    if '#' in ins.op_str and ('0x92' in ins.op_str or '0x93' in ins.op_str):
        v=ins.op_str
        hits.append((ins.address, owner(ins.address), f'{ins.mnemonic} {v}'))
prev=None
for a,o,txt in hits:
    if txt!=prev:
        print(f'{a:#08x} {o[:70]:70s} {txt}')
    prev=txt
