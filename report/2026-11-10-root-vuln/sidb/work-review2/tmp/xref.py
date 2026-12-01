import sys
from capstone import *
from capstone.arm64 import *
sys.path.insert(0,'.')
from lib import *
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM); md.detail=True
tree={}
plt=pltmap()
start,end=int(sys.argv[1],16),int(sys.argv[2],16)
o=foff(start)
prev=None
for i in md.disasm(DATA[o:o+(end-start)],start):
    if i.mnemonic in ('bl','b') and i.operands and i.operands[0].type==ARM64_OP_IMM:
        t=i.operands[0].imm
        lab = plt.get(t,(None,None,None))[2] or name_of(t) or ''
        print(f"0x{i.address:x} {i.mnemonic} 0x{t:x} {lab}")
