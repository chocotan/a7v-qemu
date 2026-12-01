import sys
from capstone import *
from capstone.arm64 import *
sys.path.insert(0,'.')
from lib import *
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM); md.detail=True
o=foff(0x1e8000); end=0x223000
pat=sys.argv[1:]
cur=None
prev=[]
for i in md.disasm(DATA[o:o+(end-0x1e8000)],0x1e8000):
    ok=any(p in i.op_str for p in pat)
    if ok:
        print(f"  0x{i.address:x}  {i.mnemonic} {i.op_str}    | {name_of(i.address)}")
