import sys, subprocess
from capstone import *
from capstone.arm64 import *
p='/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so'
data=open(p,'rb').read()
# section -> file offset mapping for first two PT_LOAD (offset==vaddr for seg1; seg2 off 0x40ebe0 va 0x41ebe0)
def fileoff(va):
    if va < 0x40e6e8: return va
    if 0x41ebe0 <= va < 0x41ebe0+0x7a8c4: return va - 0x41ebe0 + 0x40ebe0
    return None
md=Cs(CS_ARCH_ARM64, CS_MODE_ARM)
md.detail=True
def syms():
    out=subprocess.run(['readelf','-Ws',p],capture_output=True,text=True).stdout
    tab={}
    for l in out.splitlines():
        f=l.split()
        if len(f)>=8 and f[3]=='FUNC':
            try: tab[int(f[1],16)]=f[7]
            except: pass
    return tab
SY=syms()
def dis(start,end,label=''):
    off=fileoff(start)
    print(f"\n===== {label} 0x{start:x}-0x{end:x} fileoff=0x{off:x}")
    for i in md.disasm(data[off:off+(end-start)],start):
        tgt=''
        if i.operands and i.operands[0].type==ARM64_OP_IMM:
            t=i.operands[0].imm
            if t in SY: tgt='   ; '+SY[t]
            elif i.mnemonic.startswith('b') or i.mnemonic.startswith('cbnz') or i.mnemonic=='cbz': tgt=f'   ; ->0x{t:x}'
        if i.mnemonic in ('bl','b','bl.','blr','br') and i.operands:
            pass
        print(f"  0x{i.address:x}  {i.mnemonic:8s} {i.op_str}{tgt}")
if __name__=='__main__':
    a=int(sys.argv[1],16); b=int(sys.argv[2],16)
    dis(a,b,sys.argv[3] if len(sys.argv)>3 else '')
