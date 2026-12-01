#!/usr/bin/env python3
"""Print bounded disassembly and all direct Flush callsites, no input writes."""
from pathlib import Path
import re, struct
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
from elftools.elf.elffile import ELFFile
p=Path('/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so')
f=ELFFile(open(p,'rb'));sy=f.get_section_by_name('.dynsym')
ns={s['st_value']:s.name for s in sy.iter_symbols() if s['st_value']}
rs=[s for s in sy.iter_symbols() if s['st_info']['type']=='STT_FUNC' and s['st_value'] and s['st_size']]
plt=f.get_section_by_name('.plt')
for k,r in enumerate(f.get_section_by_name('.rela.plt').iter_relocations()):
    ns[plt['sh_addr']+32+16*k]=sy.get_symbol(r['r_info_sym']).name+'@plt'
def owner(a):
    matches=[s for s in rs if s['st_value']<=a<s['st_value']+s['st_size']]
    return max(matches,key=lambda s:s['st_value']).name if matches else '? (stripped local)'
t=f.get_section_by_name('.text');ins=list(Cs(CS_ARCH_ARM64,CS_MODE_ARM).disasm(t.data(),t['sh_addr']))
print('ALL DIRECT FLUSH/REGISTER/PRM4 CALLS')
for i in ins:
    if i.mnemonic in ('bl','b') and i.op_str.startswith('#'):
        a=int(i.op_str[1:],16);n=ns.get(a,'')
        if any(x in n for x in ('sidb5Flush','RegisterM4RecordInfoOnSidb','ProvisionalRepairM4')):
            print(hex(i.address),hex(a),n,'FROM',owner(i.address))
print('\nALL W28/X28 USES IN PRM4')
for i in ins:
    if 0xded48<=i.address<0xdf8a8 and re.search(r'\b[wx]28\b',i.op_str):
        print(hex(i.address),i.mnemonic,i.op_str)
print('\nGLOBAL STATE RELOCATIONS')
for r in f.get_section_by_name('.rela.dyn').iter_relocations():
    if r['r_offset'] in (0x427d40,0x428920,0x427c70,0x427798,0x427188,0x427a28,0x427920,0x4289c0,0x428348,0x427370,0x4283a8):
        print(hex(r['r_offset']),sy.get_symbol(r['r_info_sym']).name)
for a,b in [(0xded48,0xdee40),(0xdef64,0xdf090),(0xdf550,0xdf624),(0xde1c0,0xde21c),
            (0xde440,0xde4b4),(0xde708,0xde73c),(0x1f0250,0x1f02dc),(0x1f18c4,0x1f1974),
            (0x1f1d9c,0x1f21dc),(0x20de68,0x20e414),(0xd6f18,0xd7018),
            (0x12dd18,0x12ddc0),(0x12e46c,0x12e530),(0x1e8bbc,0x1e8d00),
            (0xcd29c,0xcd414),(0x1eb5e8,0x1eb784)]:
    print('\nRANGE',hex(a),hex(b),'OWNER',owner(a))
    for i in ins:
        if a<=i.address<b:
            extra=ns.get(int(i.op_str[1:],16),'') if i.mnemonic in ('bl','b') and i.op_str.startswith('#') else ''
            print(f'{i.address:x}: {i.mnemonic} {i.op_str} ; {extra}')
for s in f.iter_segments():
    if s['p_type']=='PT_LOAD' and s['p_vaddr']<=0x3771a4<s['p_vaddr']+s['p_filesz']:
        off=0x3771a4-s['p_vaddr'];print('root5_condition_target',hex(0x20e0fc+4*struct.unpack_from('b',s.data(),off+5)[0]))
