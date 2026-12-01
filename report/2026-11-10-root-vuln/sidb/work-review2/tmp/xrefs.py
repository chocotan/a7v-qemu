import sys
from capstone import *
from capstone.arm64 import *
sys.path.insert(0,'.')
from lib import *
md=Cs(CS_ARCH_ARM64,CS_MODE_ARM); md.detail=True
TARGETS={'sidb::Load':0x20e65c,'sidb::Init':0x1f3a9c,'sidb::CreateStringRecord':0x1f2248,
 'sidb::CreateArrayBinaryRecord':0x1f2dcc,'sidb::Reallocate':0x1eb784,'sidb::Flush':0x221000,
 'sidb::Unload':0x1eb5e8,'sidb::Select':0x1ef6f0,'sidb::CreateDBFile':0x20f100,
 'FindNextIndex':0x1e9cd0,'SetBitmap':0x1e9cb0,'CalcChecksum':0x1ead70,'GetSpecInfo':0x1ec73c}
# resolve full names
t,sz=syms()
res={k:[] for k in TARGETS}
o=foff(0x8c860)
for i in md.disasm(DATA[o:o+(0x36a0b0-0x8c860)],0x8c860):
    if i.mnemonic in ('bl','b') and i.operands and i.operands[0].type==ARM64_OP_IMM:
        t2=i.operands[0].imm
        for k,v in TARGETS.items():
            if t2==v: res[k].append((i.address,i.mnemonic))
for k,v in res.items():
    print(f"--- {k} @0x{TARGETS[k]:x}: {len(v)} xrefs")
    for a,m in v: print(f"   0x{a:x} {m} in {name_of(a)}")
