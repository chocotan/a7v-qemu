import sys
from capstone import *
from elftools.elf.elffile import ELFFile
P="final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
e=ELFFile(open(P,'rb'))
sec=[s for s in e.iter_sections() if s.name=='.text'][0]
base,data=sec['sh_addr'],sec.data()
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM)
a=int(sys.argv[1],16); n=int(sys.argv[2],16) if len(sys.argv)>2 else 0x80
off=a-base
for i in md.disasm(data[off:off+n],a):
    print("%x: %-8s %s"%(i.address,i.mnemonic,i.op_str))
