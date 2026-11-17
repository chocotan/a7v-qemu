import numpy as np, struct, sys
from elfutil import img
I=img()
t=I.byname['.text']; base=t['sh_addr']
raw=I.read(base,t['sh_size'])
w=np.frombuffer(raw[:len(raw)//4*4],dtype='<u4').astype(np.uint64)
def adrp_targets():
    m=(w & 0x9F000000)==0x90000000
    idx=np.nonzero(m)[0]
    ws=w[idx]
    imm=( (ws>>5 & 0x7ffff) << 2 ) | ((ws>>29)&0x3)
    imm=np.where(imm>= (1<<20), imm-(1<<21), imm)
    pc=base+idx*4
    tgt=(pc & ~0xfff) + (imm<<12)
    return idx, tgt
if __name__=='__main__':
    page=int(sys.argv[1],0)
    idx,tgt=adrp_targets()
    sel=np.nonzero(tgt==page)[0]
    print(f'adrp to page {page:#x}: {len(sel)}')
    for i in sel[:80]:
        print(f'  {base+int(idx[i])*4:#x}')
