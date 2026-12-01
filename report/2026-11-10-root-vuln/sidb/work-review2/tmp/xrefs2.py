import sys
from capstone import *
from capstone.arm64 import *
sys.path.insert(0,'.')
from lib import *
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM); md.detail=True
plt=pltmap()
want=[s.strip() for s in sys.argv[1].split(',')]
res={w:[] for w in want}
o=foff(0x8c860)
for i in md.disasm(DATA[o:o+(0x36a0b0-0x8c860)],0x8c860):
    if i.mnemonic in ('bl','b') and i.operands and i.operands[0].type==ARM64_OP_IMM:
        t2=i.operands[0].imm
        nm=None
        if t2 in plt: nm=plt[t2][2]
        else: nm=name_of(t2)
        if nm:
            for w in want:
                if nm==w: res[w].append((i.address,i.mnemonic))
for w in want:
    print(f"--- {w}: {len(res[w])} xrefs")
    for a,m in res[w]: print(f"   0x{a:x} {m} in {name_of(a)}")
