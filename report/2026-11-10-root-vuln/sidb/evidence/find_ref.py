import sys
from elftools.elf.elffile import ELFFile
LIB="/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
target=int(sys.argv[1],16)
f=open(LIB,'rb'); e=ELFFile(f)
for s in e.iter_sections():
    if not (s['sh_flags'] & 0x4) or s['sh_type']=='SHT_NOBITS': continue
    d=s.data(); base=s['sh_addr']; n=len(d)//4
    adrp={}
    for i in range(n):
        w=int.from_bytes(d[i*4:i*4+4],'little'); pc=base+i*4
        if (w & 0x9F00001F)==0x90000000:
            rd=w&0x1f; imm=((w>>5)&0x7ffff)<<2 | ((w>>29)&3)
            if imm&(1<<20): imm-=(1<<21)
            adrp[rd]=(pc,(pc&~0xfff)+(imm<<12)); continue
        rd=w&0x1f; rn=(w>>5)&0x1f
        val=None
        if (w & 0xFFC00000)==0xF9400000:      # LDR x, [x, #imm12*8]
            val=((w>>10)&0xfff)*8
        elif (w & 0xFFC00000)==0xB9400000:    # LDR w
            val=((w>>10)&0xfff)*4
        elif (w & 0xFF800000)==0x91000000:    # ADD imm
            val=((w>>10)&0xfff)<<(12 if (w>>22)&1 else 0)
        elif (w & 0xF9C00000)==0xF1000000:
            val=None
        elif (w & 0xFF800000)==0x51000000:
            val=None
        if val is None: continue
        if rn in adrp:
            apc,page=adrp[rn]
            if pc-apc<=28 and page+val==target:
                print(f"0x{pc:x} ref -> 0x{target:x} (adrp@0x{apc:x}) sec={s.name}")
