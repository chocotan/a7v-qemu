import sys, struct
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN
from elfutil import img
I=img()
md=Cs(CS_ARCH_ARM64,CS_MODE_LITTLE_ENDIAN); md.detail=False
def dis(a,n=60,show_data=True):
    code=I.read(a,n*4)
    out=[]
    for ins in md.disasm(code,a):
        line=f'{ins.address:#010x}  {ins.mnemonic:8s} {ins.op_str}'
        if show_data and ins.mnemonic in ('adrp',):
            try:
                pg=int(ins.op_str.split(',')[1].strip().lstrip('#'),0)
                line+=f'   ; page {pg:#x}'
            except Exception: pass
        out.append(line)
    return '\n'.join(out)
def datarefs(a,n=200):
    """resolve adrp+add / adrp+ldr pairs to absolute addresses"""
    code=I.read(a,n*4); res=[]; regs={}
    for ins in md.disasm(code,a):
        if ins.mnemonic=='adrp':
            r,imm=ins.op_str.split(', '); regs[r]=int(imm.lstrip('#'),0)
        elif ins.mnemonic in ('add','ldr','str','ldrb','ldrh','ldrsb','ldrsh','ldrsw','ldrsb') and regs:
            parts=ins.op_str.split(', ')
            if len(parts)>=2 and parts[1].startswith('#'):
                try:
                    off=int(parts[1].lstrip('#'),0)
                except Exception: continue
                base=None
                for r,v in regs.items():
                    if parts[0]==r or parts[0]==f'w{r[1:]}': base=v
                if base is None and len(parts)>=3 and 'x' in parts[1]:
                    pass
                if base is not None:
                    res.append((ins.address, ins.mnemonic, parts[0], base+off))
    return res
if __name__=='__main__':
    a=int(sys.argv[1],0); n=int(sys.argv[2]) if len(sys.argv)>2 else 60
    print(dis(a,n))
