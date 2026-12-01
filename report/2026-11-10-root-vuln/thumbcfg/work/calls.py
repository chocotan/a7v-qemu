import sys,json
from capstone import Cs,CS_ARCH_ARM64,CS_MODE_ARM
from elftools.elf.elffile import ELFFile
p='/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/appFw.so'
f=open(p,'rb'); e=ELFFile(f); s=e.get_section_by_name('.text')
base=s['sh_addr']; data=s.data()
want={int(x,0) for x in sys.argv[1:]}
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM); md.detail=True
out={w:[] for w in want}
for ins in md.disasm(data,base):
    if ins.mnemonic in ('bl','b') and ins.operands and ins.operands[0].type==2:
        t=ins.operands[0].imm
        if t in want: out[t].append((ins.address,ins.mnemonic))
for w in sorted(want):
    print(hex(w), [(hex(a),m) for a,m in out[w]])
