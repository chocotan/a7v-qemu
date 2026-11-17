import struct, sys, bisect, re, collections
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN
from elftools.elf.elffile import ELFFile
path=sys.argv[1]; lo=int(sys.argv[2],0); hi=int(sys.argv[3],0)
e=ELFFile(open(path,'rb'))
syms=[]
for sec in ('.dynsym','.symtab'):
    s=e.get_section_by_name(sec)
    if not s: continue
    for sym in s.iter_symbols():
        if sym.name and sym['st_value'] and sym['st_info']['type']=='STT_FUNC':
            syms.append((sym['st_value'],sym.name))
syms.sort(); starts=[x[0] for x in syms]
def owner(a):
    i=bisect.bisect_right(starts,a)-1
    return syms[i][1] if i>=0 else '?'
t=e.get_section_by_name('.text'); code=t.data(); base=t['sh_addr']
md=Cs(CS_ARCH_ARM64,CS_MODE_LITTLE_ENDIAN)
agg=collections.defaultdict(list)
immre=re.compile(r'#(-?0x[0-9a-f]+|-?\d+)')
for ins in md.disasm(code,base):
    m=re.search(r'\b(cmp|mov|movz|movk|sub|add|and)\b', ins.mnemonic)
    if not m: continue
    mm=immre.search(ins.op_str)
    if not mm: continue
    try: v=int(mm.group(1),0)
    except: continue
    if lo<=v<=hi:
        agg[(owner(ins.address))].append((ins.address,ins.mnemonic,ins.op_str))
res=sorted(agg.items(), key=lambda kv:-len(kv[1]))
for name,lst in res[:15]:
    vals=sorted({int(immre.search(t2).group(1),0) for _,_,t2 in lst if immre.search(t2)})
    print(f'== {name}  hits={len(lst)} distinct={[hex(v) for v in vals][:20]}')
    for a,mn,op in lst[:20]: print(f'   {a:#08x} {mn} {op}')
