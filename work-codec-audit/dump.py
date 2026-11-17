#!/usr/bin/env python3
"""dump.py <elf> <vaddr> <bytes>  -- dump words with string/symbol annotation."""
import struct,sys
p=sys.argv[1]; base=int(sys.argv[2],16); n=int(sys.argv[3],16)
d=open(p,'rb').read()
e_shoff,=struct.unpack_from('<Q',d,0x28)
e_shentsize,e_shnum,e_shstrndx=struct.unpack_from('<HHH',d,0x3a)
sh=[]
for i in range(e_shnum):
    off=e_shoff+i*e_shentsize
    v=struct.unpack_from('<IIQQQQIIQQ',d,off)
    sh.append(dict(nameoff=v[0],typ=v[1],addr=v[3],offset=v[4],size=v[5],link=v[6]))
o=sh[e_shstrndx]['offset']
for s in sh:
    q=o+s['nameoff']; s['name']=d[q:d.index(b'\0',q)].decode()
def v2o(v):
    for s in sh:
        if s['addr'] and s['addr']<=v<s['addr']+s['size'] and s['typ']!=8:
            return s['offset']+v-s['addr']
def cs(v):
    off=v2o(v)
    if off is None: return None
    e=d.find(b'\0',off,off+100)
    b=d[off:e]
    try:
        s=b.decode()
        return s if s and all(32<=ord(c)<127 for c in s) else None
    except: return None
syms={}
for s in sh:
    if s['typ']==11:
        strtab=sh[s['link']]
        for i in range(s['size']//24):
            off=s['offset']+i*24
            n_,info,other,shndx,val,sz=struct.unpack_from('<IBBHQQ',d,off)
            if val:
                q=strtab['offset']+n_
                syms.setdefault(val,d[q:d.index(b'\0',q)].decode())
off=v2o(base)
for i in range(0,n,8):
    val,=struct.unpack_from('<Q',d,off+i)
    ann=''
    s=cs(val)
    if s: ann=f'  "{s}"'
    elif val in syms: ann='  <'+syms[val]+'>'
    elif 0x95ec0<=val<0x36a0b0: ann='  .text+'+hex(val)
    print(f"0x{base+i:08x}  {val:#018x}{ann}")
