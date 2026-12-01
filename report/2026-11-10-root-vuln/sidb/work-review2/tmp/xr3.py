import sys
from capstone import *
from capstone.arm64 import *
sys.path.insert(0,'.')
from lib import *
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM); md.detail=True
plt=pltmap()
key=sys.argv[1]
hits=[]
o=foff(0x8c860)
for i in md.disasm(DATA[o:o+(0x36a0b0-0x8c860)],0x8c860):
    if i.mnemonic=='bl' and i.operands and i.operands[0].type==ARM64_OP_IMM:
        t=i.operands[0].imm
        nm=plt.get(t,(None,None,None))[2] or name_of(t) or ''
        if key in nm: hits.append((i.address,t,nm))
print(f"{len(hits)} calls to symbols containing '{key}'")
seen=set()
for a,t,nm in hits:
    print(f"  0x{a:x} -> 0x{t:x} {nm}  in {name_of(a)} ")
