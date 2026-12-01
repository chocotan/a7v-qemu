import sys
from capstone import *
from capstone.arm64 import *
sys.path.insert(0,'.')
from lib import *
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM); md.detail=True
plt=pltmap(); inv={v[2]:k for k,v in plt.items()}
targets=['posix_memalign','malloc','calloc','realloc','memalign','mmap','mmap64','mremap','sbrk','brk','free','munmap','aligned_alloc','valloc']
print("PLT addrs:", {t:hex(inv[t]) for t in targets if t in inv})
o=foff(0x8c860); end=0x36a0b0
res={}
run=None
for i in md.disasm(DATA[o:o+(end-0x8c860)],0x8c860):
    if i.mnemonic=='bl' and i.operands and i.operands[0].type==ARM64_OP_IMM:
        t=i.operands[0].imm
        nm=plt.get(t,(None,None,None))[2]
        if nm is None: nm=name_of(t) or ''
        base=nm.split('@')[0] if '@' in nm else nm
        if base in targets:
            res.setdefault(base,[]).append(i.address)
for k,v in sorted(res.items()):
    print(f"--- {k}: {len(v)} call sites")
    for a in v:
        print(f"   0x{a:x} in {name_of(a)}")
