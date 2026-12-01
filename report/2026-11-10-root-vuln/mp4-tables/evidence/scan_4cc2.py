#!/usr/bin/env python3
"""Scan .text for 4CC immediates, both byte orders, window=4 insns."""
import sys, struct
from elftools.elf.elffile import ELFFile
P=sys.argv[1]
TAGS=[b'ftyp',b'moov',b'mvhd',b'trak',b'tkhd',b'edts',b'elst',b'mdia',b'mdhd',
      b'hdlr',b'minf',b'vmhd',b'smhd',b'dinf',b'stbl',b'stsd',b'stts',b'ctts',
      b'stsc',b'stsz',b'stz2',b'stco',b'co64',b'stss',b'udta',b'meta',b'avcC',
      b'hvcC',b'avc1',b'hvc1',b'hev1',b'mp4v',b'encv',b'jpgs',b'jumd',b'sgpd',
      b'pasp',b'colr',b'clap',b'wave',b'esds',b'btrt',b'url ',b'dref',b'styp',
      b'moof',b'mdat',b'sidx',b'tfhd',b'trun',b'elng',b'skip',b'free',b'wide',
      b'sthd',b'nmhd',b'gmhd',b'sdtp',b'stsh',b'padb',b'stdp',b'subs',b'sbgp',
      b'saiz',b'saio',b'ipro',b'sinf',b'frma',b'schm',b'schi',b'tenc',b'pssh']
f=open(P,'rb'); e=ELFFile(f)
tx=e.get_section_by_name('.text'); tb=tx.data(); base=tx['sh_addr']
def sec(n): return e.get_section_by_name(n)
ro=sec('.rodata'); rob=ro.data(); robase=ro['sh_addr']
WANT=set()
for t in TAGS:
    WANT.add(t); WANT.add(bytes(reversed(t)))
WANT.add(b'avc1')
ins=struct.unpack_from('<%dI'%(len(tb)//4),tb,0)
def dz(w):
    if (w&0x7f800000)==0x52800000: return ('movz',(w)&0x1f,(w>>5)&0xffff,(w>>21)&3)
    if (w&0x7f800000)==0x72800000: return ('movk',(w)&0x1f,(w>>5)&0xffff,(w>>21)&3)
    return None
res=[]
for i,w in enumerate(ins):
    a=dz(w)
    if not a or a[0]!='movz': continue
    r=a[1]; val=a[2]
    # look ahead up to 5 for movk same reg lsl16
    for k in range(1,6):
        if i+k>=len(ins): break
        b=dz(ins[i+k])
        if not b: 
            # allow non-movz/movk in between only if it's a different reg op; keep scanning
            continue
        if b[0]!='movk' or b[1]!=r: continue
        if b[3]!=1: continue
        full = val | (b[2]<<16)
        s=struct.pack('<I',full)
        if s in WANT:
            res.append((i*4+base, i+k*4+base, s, r))
        break
# dedupe
seen=set()
for va,va2,s,r in res:
    k=(s,va)
    if k in seen: continue
    seen.add(k)
    print(f"{s.decode(errors='replace')}  movz@{va:#x} movk@{va2:#x}  w{r}  bytes={s.hex()}")
# also: single movz holding 4CC with high half already zero (e.g. 'ftyp' impossible) - skip
# rodata refs: find ADRP+ADD targeting 4CC positions
print("\n== rodata 4CC referenced by ADRP+ADD ==")
import bisect
def adrp_add_pairs(target):
    out=[]
    for i in range(len(ins)-1):
        w=ins[i]; w2=ins[i+1]
        if (w&0x9f000000)!=0x90000000: continue
        rd=w&0x1f; immlo=(w>>29)&3; immhi=(w>>5)&0x7ffff
        imm=(immhi<<2)|immlo
        if imm & (1<<20): imm-=(1<<21)
        pc=(i*4+base)&~0xfff
        page=pc+ (imm<<12)
        # ADD imm (0x91...) 64-bit
        if (w2&0xffc00000)!=0x91000000: continue
        rn=w2&0x1f; imm12=(w2>>10)&0xfff; sh=(w2>>22)&3
        if rn!=rd: continue
        addr=page+(imm12<<(12 if sh else 0))
        if addr==target: out.append(i*4+base)
    return out
for t in TAGS:
    i=0
    while True:
        i=rob.find(t,i)
        if i<0: break
        va=robase+i
        # require that it looks like a standalone 4CC (not inside a longer string)
        pre = rob[i-1] if i>0 else 0
        post = rob[i+4] if i+4<len(rob) else 0
        if not (32<=pre<127) and not (32<=post<127):
            x=adrp_add_pairs(va)
            if x: print(f"  {t.decode()} @{va:#x}: {[hex(y) for y in x]}")
        i+=1
