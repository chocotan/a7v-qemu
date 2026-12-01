import sys
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
from elftools.elf.elffile import ELFFile

def load(p):
    f=open(p,'rb'); e=ELFFile(f); s=e.get_section_by_name('.text')
    return s['sh_addr'], s.data()

def find_start(base, data, addr, win=0x6000):
    md=Cs(CS_ARCH_ARM64, CS_MODE_ARM); md.detail=True
    lo=max(base, addr-win)
    prev=None
    for ins in md.disasm(data[lo-base:addr-base+4], lo):
        m=ins.mnemonic; ops=ins.operands
        if ins.address>addr: break
        prologue=False
        if m=='paciasp': prologue=True
        if m=='stp' and len(ops)==3 and ins.op_str.startswith('x29, x30, [sp, #-'):
            prologue=True
        if m=='sub' and ins.op_str.startswith('sp, sp, #0x'):
            prologue=True
        if prologue: prev=ins.address
    return prev

if __name__=='__main__':
    p=sys.argv[1]; base,data=load(p)
    for a in sys.argv[2:]:
        a=int(a,0); s=find_start(base,data,a)
        print(hex(a), '->', hex(s) if s else None, 'off +%#x'%(a-s) if s else '')
