import sys
from elftools.elf.elffile import ELFFile
LIB="/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
lo,hi=int(sys.argv[1],16),int(sys.argv[2],16)
f=open(LIB,'rb'); e=ELFFile(f)
tot=0
for s in e.iter_sections():
    if not (s['sh_flags'] & 0x4) or s['sh_type']=='SHT_NOBITS': continue
    d=s.data(); base=s['sh_addr']; n=len(d)//4
    words=[int.from_bytes(d[i*4:i*4+4],'little') for i in range(n)]
    adrp={}
    for i,w in enumerate(words):
        pc=base+i*4
        if (w & 0x9F00001F)==0x90000000:
            rd=w&0x1f; immlo=(w>>29)&3; immhi=(w>>5)&0x7ffff
            imm=(immhi<<2)|immlo
            if imm&(1<<20): imm-=(1<<21)
            adrp[rd]=(pc,(pc&~0xfff)+(imm<<12))
        elif (w & 0xFF800000)==0x91000000:
            rd=w&0x1f; rn=(w>>5)&0x1f; sh=(w>>22)&1; imm12=(w>>10)&0xfff
            v=imm12<<(12 if sh else 0)
            if rn in adrp:
                apc,page=adrp[rn]
                if pc-apc<=32:
                    a=page+v
                    if lo<=a<hi:
                        tot+=1
                        print(f"0x{pc:x} -> 0x{a:x} (adrp@0x{apc:x}) sec={s.name}")
print("total",tot, file=sys.stderr)
