#!/usr/bin/env python3
"""Dump function around an address with ADRP+ADD string resolution.
Usage: func_dump.py <elf> <vaddr> [back_bytes] [fwd_bytes]
"""
import struct, sys
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN

def load(path):
    d = open(path, 'rb').read()
    e_shoff, = struct.unpack_from('<Q', d, 0x28)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from('<HHH', d, 0x3a)
    sh = []
    for i in range(e_shnum):
        off = e_shoff + i*e_shentsize
        vals = struct.unpack_from('<IIQQQQIIQQ', d, off)
        sh.append(dict(idx=i, nameoff=vals[0], typ=vals[1], addr=vals[3], offset=vals[4], size=vals[5], link=vals[6]))
    shstr_off = sh[e_shstrndx]['offset']
    for s in sh:
        o = shstr_off + s['nameoff']
        s['name'] = d[o:d.index(b'\0', o)].decode()
    return d, sh

class Ctx:
    def __init__(self, d, sh):
        self.d = d; self.sh = sh
        self.rd = [(s['addr'], s['size'], s['offset']) for s in sh
                   if s['name'] in ('.rodata','.data.rel.ro','.data')]
        self.symnames = self.load_syms()
    def load_syms(self):
        # dynsym addr->name (mostly imported, value 0); also export table for reference
        m = {}
        for s in self.sh:
            if s['typ'] == 11:
                strtab = self.sh[s['link']]
                for i in range(s['size']//24):
                    off = s['offset'] + i*24
                    st_name, info, other, shndx, val, sz = struct.unpack_from('<IBBHQQ', self.d, off)
                    if val:
                        o = strtab['offset'] + st_name
                        m.setdefault(val, self.d[o:self.d.index(b'\0', o)].decode())
        return m
    def v2o(self, v):
        for addr, size, off in self.rd:
            if addr <= v < addr+size:
                return off + (v-addr)
        return None
    def cstr(self, v, maxlen=120):
        o = self.v2o(v)
        if o is None: return None
        e = self.d.find(b'\0', o, o+maxlen)
        if e < 0: return None
        b = self.d[o:e]
        try:
            s = b.decode('utf-8')
        except Exception:
            return None
        if s and all(32 <= ord(c) < 127 or c in '\n\t\r' for c in s) and len(s) >= 2:
            return s
        return None

def dump(path, center, back=1400, fwd=200):
    d, sh = load(path)
    ctx = Ctx(d, sh)
    text = [s for s in sh if s['name'] == '.text'][0]
    lo = max(text['addr'], center - back)
    hi = min(text['addr']+text['size'], center + fwd)
    lo_off = text['offset'] + (lo - text['addr'])
    code = d[lo_off:lo_off + (hi-lo)]
    md = Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN)
    adrp = {}
    out = []
    for ins in md.disasm(code, lo):
        line = f"0x{ins.address:08x}  {ins.mnemonic:8s} {ins.op_str}"
        if ins.mnemonic == 'adrp':
            parts = ins.op_str.split(', ')
            if len(parts) == 2:
                try: adrp[parts[0]] = (int(parts[1],16), ins.address)
                except ValueError: pass
        elif ins.mnemonic in ('add','ldr') and ins.op_str.count('x') >= 2:
            # add x0, x0, #imm  /  ldr x0, [x0, #imm]
            parts = [p.strip() for p in ins.op_str.split(',')]
            if len(parts) >= 3 and parts[1] in adrp:
                key = parts[1]
                base, _ = adrp[key]
                try:
                    if ins.mnemonic == 'add' and parts[2].startswith('#'):
                        v = base + int(parts[2][1:], 16)
                        s = ctx.cstr(v)
                        if s is not None:
                            line += f'   ; @0x{v:x} "{s}"'
                        else:
                            line += f'   ; @0x{v:x}'
                        if parts[0] == key: del adrp[key]
                    elif ins.mnemonic == 'ldr' and parts[-1].startswith('#'):
                        v = base + int(parts[-1][2:].rstrip(']'), 16)
                        line += f'   ; ptr@0x{v:x}'
                        sp = ctx.cstr(v)
                        if sp: line += f' -> "{sp}"'
                except ValueError:
                    pass
        # annotate bl targets with symbol names
        if ins.mnemonic in ('bl','b') and ins.op_str.startswith('#'):
            try:
                t = int(ins.op_str[1:], 16)
                if t in ctx.symnames:
                    line += f"   <{ctx.symnames[t]}>"
            except ValueError:
                pass
        out.append(line)
    print('\n'.join(out))

if __name__ == '__main__':
    p, a = sys.argv[1], int(sys.argv[2], 16)
    back = int(sys.argv[3]) if len(sys.argv) > 3 else 1400
    fwd = int(sys.argv[4]) if len(sys.argv) > 4 else 200
    dump(p, a, back, fwd)
