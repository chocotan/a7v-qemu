#!/usr/bin/env python3
"""Clean 4CC immediate scan: movz wN,#x [gap<=2 non-branch] movk wN,#y,lsl#16."""
import sys, struct
from elftools.elf.elffile import ELFFile
P=sys.argv[1]
f=open(P,'rb'); e=ELFFile(f)
tx=e.get_section_by_name('.text'); tb=tx.data(); base=tx['sh_addr']
ins=struct.unpack_from('<%dI'%(len(tb)//4),tb,0)
N=len(ins)
def dz(w):
    if (w&0x7f800000)==0x52800000: return ('movz',w&0x1f,(w>>5)&0xffff,(w>>21)&3)
    if (w&0x7f800000)==0x72800000: return ('movk',w&0x1f,(w>>5)&0xffff,(w>>21)&3)
    return None
BRANCH=(0x14000000,0xd6000000,0xd6100000,0xd63f0000)
def isbranch(w):
    return ((w&0x7c000000)==0x14000000) or ((w&0xfffffc1f)==0xd65f0000) or ((w&0xff000010)==0x54000000) or ((w&0x7c000000)==0x34000000&0)
def printable4(b): return all(0x20<=c<0x7f for c in b)
out=[]
for i in range(N):
    a=dz(ins[i])
    if not a or a[0]!='movz': continue
    r=a[1]
    for k in (1,2,3):
        j=i+k
        if j>=N: break
        b=dz(ins[j])
        if b is None:
            if (ins[i+k]&0x7c000000)==0x14000000: break
            continue
        if b[1]!=r: 
            break
        if b[0]=='movk' and b[3]==1:
            full=a[2]|(b[2]<<16)
            sb=struct.pack('<I',full); sbr=bytes(reversed(sb))
            if printable4(sb) or printable4(sbr):
                fl = sb.decode() if printable4(sb) else 'rev_'+sbr.decode()
                pass
                out.append((i*4+base, fl, sb.hex()))
        break
for va,tag,h in out:
    print(f"{va:#010x}  {tag}")
print("count",len(out))
