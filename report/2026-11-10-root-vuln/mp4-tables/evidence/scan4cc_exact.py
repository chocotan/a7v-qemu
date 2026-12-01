#!/usr/bin/env python3
"""Exact 4CC immediate search: for tag T and reg r, find MOVZ(low16)/MOVK(high16,lsl16) pairs,
both byte orders. Prints VA and which order matched."""
import sys, struct
from elftools.elf.elffile import ELFFile
P=sys.argv[1]
TAGS="ftyp moov mvhd trak tkhd edts elst mdia mdhd hdlr minf vmhd smhd dinf stbl stsd stts ctts stsc stsz stz2 stco co64 stss udta meta avcC hvcC avc1 hvc1 hev1 mp4v encv jpgs jumd sgpd pasp colr clap wave esds btrt dref styp moof mdat sidx tfhd trun elng skip free wide nmhd gmhd sdtp stsh padb stdp subs sbgp saiz saio ipro sinf frma schm schi tenc pssh".split()
f=open(P,'rb'); e=ELFFile(f)
tx=e.get_section_by_name('.text'); tb=tx.data(); base=tx['sh_addr']
def movz(rd,imm): return 0x52800000 | (imm&0xffff)<<5 | rd
def movk(rd,imm,hw=1): return 0x72800000 | (hw&3)<<21 | (imm&0xffff)<<5 | rd
hits=[]
for tag in TAGS:
    b=tag.encode()
    sw=bytes(reversed(b))
    for order,val in (('fwd',struct.unpack('<I',sw)[0]), ('rev',struct.unpack('<I',b)[0])):
        lo=val&0xffff; hi=(val>>16)&0xffff
        for r in range(32):
            pat=struct.pack('<II',movz(r,lo),movk(r,hi))
            i=0
            while True:
                i=tb.find(pat,i)
                if i<0: break
                if i%4==0:
                    hits.append((i+base,tag,order,r))
                i+=1
hits.sort()
for va,tag,order,r in hits:
    print(f"{va:#010x}  {tag:5s} {order} w{r}")
print("total",len(hits))
