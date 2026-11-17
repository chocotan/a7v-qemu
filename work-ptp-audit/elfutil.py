import struct, bisect
from elftools.elf.elffile import ELFFile
PATH='/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/appFw.so'
class Img:
    def __init__(self, path=PATH):
        self.f=open(path,'rb'); self.e=ELFFile(self.f)
        self.secs=[s for s in self.e.iter_sections() if s['sh_addr'] and s['sh_type']!='SHT_NOBITS']
        self.secs.sort(key=lambda s:s['sh_addr'])
        self.starts=[s['sh_addr'] for s in self.secs]
        self.byname={s.name:s for s in self.e.iter_sections()}
        rel=self.e.get_section_by_name('.rela.dyn'); d=rel.data()
        self.relocs=[]  # (offset, type, addend)
        for i in range(len(d)//24):
            off,info,add=struct.unpack_from('<QQq',d,i*24)
            self.relocs.append((off,info&0xffffffff,add))
        self.relocs.sort()
        self.reloc_at={}
        for off,t,add in self.relocs:
            if t==0x403: self.reloc_at[off]=add
        self.reloc_off=[r[0] for r in self.relocs]
    def sec_of(self,va):
        i=bisect.bisect_right(self.starts,va)-1
        if i<0: return None
        s=self.secs[i]
        if va < s['sh_addr']+s['sh_size']: return s
        return None
    def read(self,va,n):
        out=b''
        while n>0:
            s=self.sec_of(va)
            if s is None: raise ValueError('unmapped %#x'%va)
            o=s['sh_offset']+(va-s['sh_addr'])
            k=min(n, s['sh_addr']+s['sh_size']-va)
            self.f.seek(o); out+=self.f.read(k); va+=k; n-=k
        return out
    def u64(self,va): return struct.unpack('<Q',self.read(va,8))[0]
    def ptr(self,va):
        return self.reloc_at.get(va, self.u64(va))
    def cstr(self,va, maxlen=300):
        b=b''
        try:
            while len(b)<maxlen:
                c=self.read(va+len(b),1)
                if c==b'\0': break
                b+=c
        except ValueError: pass
        return b.decode('utf-8','replace')
    def is_text(self,va):
        t=self.byname['.text']; return t['sh_addr']<=va<t['sh_addr']+t['sh_size']
    def relocs_in(self,a,b):
        i=bisect.bisect_left(self.reloc_off,a); out=[]
        while i<len(self.relocs) and self.relocs[i][0]<b:
            out.append(self.relocs[i]); i+=1
        return out
IMG=None
def img():
    global IMG
    if IMG is None: IMG=Img()
    return IMG
