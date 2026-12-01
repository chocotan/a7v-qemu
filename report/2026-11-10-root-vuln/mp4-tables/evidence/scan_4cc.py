#!/usr/bin/env python3
"""Read-only scan of libmpr.so for ISO-BMFF 4CC constants.
Two encodings:
  A) ASCII in .rodata referenced via ADRP+ADD
  B) immediate build: movz wN,#hi ; movk wN,#lo,lsl#16  (or reversed order)
Prints VA of each site."""
import sys, struct
from elftools.elf.elffile import ELFFile

P = sys.argv[1]
TAGS = [b'ftyp',b'moov',b'mvhd',b'trak',b'tkhd',b'edts',b'elst',b'mdia',b'mdhd',
        b'hdlr',b'minf',b'vmhd',b'smhd',b'dinf',b'stbl',b'stsd',b'stts',b'ctts',
        b'stsc',b'stsz',b'stz2',b'stco',b'co64',b'stss',b'udta',b'meta',b'avcC',
        b'hvcC',b'avc1',b'hvc1',b'hev1',b'mp4v',b'encv',b'jpgs',b'jumd',b'uuid',
        b'sgpd',b'pasp',b'colr',b'clap',b'wave',b'esds',b'btrt',b'url ',b'dref',
        b'styp',b'moof',b'mdat',b'sidx',b'tfhd',b'trun']

f = open(P,'rb'); e = ELFFile(f)
def sec(n): return e.get_section_by_name(n)
ro = sec('.rodata'); tx = sec('.text'); da = sec('.data')
rob = ro.data(); robase = ro['sh_addr']
txb = tx.data(); txbase = tx['sh_addr']
dab = da.data(); dabase = da['sh_addr']

print("== A) ASCII 4CC in .rodata ==")
for t in TAGS:
    i = 0
    while True:
        i = rob.find(t, i)
        if i < 0: break
        print(f"  {t.decode()} .rodata VA {robase+i:#x}")
        i += 1
print("== A2) ASCII 4CC in .data ==")
for t in TAGS:
    i = 0
    while True:
        i = dab.find(t, i)
        if i < 0: break
        print(f"  {t.decode()} .data VA {dabase+i:#x}")
        i += 1

# B) immediate pattern scan over .text: movz wN,#imm16 ; movk wN,#imm16,lsl#16
print("== B) movz/movk immediate 4CC in .text ==")
ins = struct.unpack_from('<%dI'%(len(txb)//4), txb, 0)
def decode(w):
    if (w & 0x7f800000) == 0x52800000:  # MOVZ 32
        return ('movz', (w>>0)&0x1f, (w>>5)&0xffff, (w>>21)&3)
    if (w & 0x7f800000) == 0x72800000:  # MOVK 32
        return ('movk', (w>>0)&0x1f, (w>>5)&0xffff, (w>>21)&3)
    return None
seen=set()
for i in range(len(ins)-1):
    a=decode(ins[i]); b=decode(ins[i+1])
    if not a or not b: continue
    if a[0]!='movz' or b[0]!='movk': continue
    if a[1]!=b[1]: continue
    if a[3]!=0 or b[3]!=1: continue
    val = a[2] | (b[2]<<16)
    s = struct.pack('<I', val)
    if s in TAGS:
        va = txbase + i*4
        print(f"  {s.decode()} @ {va:#x}   reg w{a[1]}  (movz/movk)")
        seen.add((s,va))
# reversed order movk then movz? usually movz first. also mov w,#imm via movz.
print("== B2) single MOVZ (ASCII with zero high half, e.g. no) ==")
print("done")
