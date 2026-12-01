from elftools.elf.elffile import ELFFile
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
from capstone.arm64 import ARM64_OP_IMM, ARM64_OP_REG, ARM64_OP_MEM

def load(path):
    with open(path,'rb') as f:
        e=ELFFile(f)
        text=e.get_section_by_name('.text')
        data=text.data(); base=text['sh_addr']
    md=Cs(CS_ARCH_ARM64,CS_MODE_ARM); md.detail=True
    return {i.address:i for i in md.disasm(data, base)}

def reg(ins, op):
    if op.type==ARM64_OP_REG: return ins.reg_name(op.reg)
    if op.type==ARM64_OP_MEM and op.mem.base: 
        return ins.reg_name(op.mem.base)
    return None

def xrefs(insmap, tgt, width=0x1000):
    hits=[]; adrp={}
    for a in sorted(insmap):
        i=insmap[a]
        if i.mnemonic=='adrp' and i.operands:
            d=reg(i,i.operands[0]); imm=i.operands[1].imm & ~0xfff
            adrp[d]=imm
        elif i.mnemonic in ('add','ldr','ldrb','ldrh','ldrsw','str','strb','adds'):
            ops=i.operands
            if len(ops)>=2:
                base=None; off=0
                if ops[1].type==ARM64_OP_MEM:
                    b=ops[1].mem.base
                    if b==0: continue
                    base=i.reg_name(b); off=ops[1].mem.disp
                elif len(ops)==3 and ops[2].type==ARM64_OP_IMM:
                    base=reg(i,ops[1]); off=ops[2].imm
                if base in adrp and adrp[base]+off==tgt:
                    hits.append(a)
    return hits
