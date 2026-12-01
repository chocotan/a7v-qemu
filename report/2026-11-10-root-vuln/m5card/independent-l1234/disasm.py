#!/usr/bin/env python3
"""Read ELF and print requested virtual address ranges with PLT names."""
import sys
from elftools.elf.elffile import ELFFile
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
from pathlib import Path
LIB=Path(__file__).resolve().parents[6]/'a7m5-qemu/runtime/original-usr/lib/libmpr.so'
# Explicit stable target; no guessing from current working directory.
LIB=Path('/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so')
e=ELFFile(open(LIB,'rb'));sym=e.get_section_by_name('.dynsym')
names={s['st_value']:s.name for s in sym.iter_symbols() if s['st_value']}
plt=e.get_section_by_name('.plt')
for k,r in enumerate(e.get_section_by_name('.rela.plt').iter_relocations()):
 names[plt['sh_addr']+32+16*k]=sym.get_symbol(r['r_info_sym']).name+'@plt'
cs=Cs(CS_ARCH_ARM64,CS_MODE_ARM)
for arg in sys.argv[1:]:
 a,b=[int(v,16) for v in arg.split(':')];print('\nRANGE',hex(a),hex(b))
 for seg in e.iter_segments():
  if seg['p_type']=='PT_LOAD' and seg['p_vaddr']<=a<seg['p_vaddr']+seg['p_filesz']:
   code=seg.data()[a-seg['p_vaddr']:b-seg['p_vaddr']];break
 else:raise ValueError(arg)
 for i in cs.disasm(code,a):
  extra=names.get(int(i.op_str[1:],16),'') if i.mnemonic in ('bl','b') and i.op_str.startswith('#') else ''
  print(f'{i.address:08x}: {i.mnemonic} {i.op_str} ; {extra}')
