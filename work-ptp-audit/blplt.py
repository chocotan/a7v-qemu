import numpy as np, struct, bisect, collections
from elfutil import img
I=img()
# plt map: .got.plt relocs -> symbol ; stub i at plt+16*(i+1)? use .rela.plt order
plt=I.byname['.plt']; gotplt=I.byname['.got.plt']
rel=I.e.get_section_by_name('.rela.plt'); d=rel.data()
names=[]
for i in range(len(d)//24):
    off,info,add=struct.unpack_from('<QQq',d,i*24)
    names.append((off,info>>32))
# dynsym lookup by index
ds=I.e.get_section_by_name('.dynsym')
sym=lambda idx: ds.get_symbol(idx).name
got2sym={}
for i,(off,idx) in enumerate(names):
    got2sym[gotplt['sh_addr']+8*(i+3)]=sym(idx)
plt2sym={}
for i,(off,idx) in enumerate(names):
    if gotplt['sh_addr']+8*(i+3)==off:
        pass
# stub address: plt entry for entry i is plt+16*(i+1); its adrp/ldr loads got.plt
# derive by scanning plt code
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN
md=Cs(CS_ARCH_ARM64,CS_MODE_LITTLE_ENDIAN); md.detail=False
code=I.read(plt['sh_addr'],plt['sh_size'])
cur=None
for ins in md.disasm(code,plt['sh_addr']):
    if ins.mnemonic=='adrp':
        cur=int(ins.op_str.split(', ')[1].lstrip('#'),0)
    elif ins.mnemonic=='ldr' and cur is not None:
        try:
            off=int(ins.op_str.split('#')[1].rstrip(']'),0)
        except Exception:
            cur=None; continue
        t=cur+off
        if t in got2sym: plt2sym[ins.address-4]=got2sym[t]
        cur=None
print('plt stubs mapped',len(plt2sym))
t=I.byname['.text']; base=t['sh_addr']
raw=I.read(base,t['sh_size'])
w=np.frombuffer(raw[:len(raw)//4*4],dtype='<u4').astype(np.int64)
m=(w & 0xFC000000)==0x94000000
idx=np.nonzero(m)[0]
imm=w[idx] & 0x03FFFFFF
imm=np.where(imm>=(1<<25), imm-(1<<26), imm)
pc=base+idx*4
tg=(pc+imm*4)
calls=collections.defaultdict(list)
for a,tt in zip(pc.tolist(), tg.tolist()):
    if tt in plt2sym:
        calls[plt2sym[tt]].append(a)
import pickle; pickle.dump(dict(calls), open('calls.pkl','wb'))
for k in ('strcpy','execl','strcat','sprintf','memcpy','__strncat_chk','__strncpy_chk','strncpy','dlopen','system','popen'):
    print(k, len(calls.get(k,[])))
