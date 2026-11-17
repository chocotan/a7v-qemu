#!/usr/bin/env python3
"""Find PLT stubs for target GOT slots, then scan .text for BL/B to them. v2"""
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
        sh.append(dict(idx=i, nameoff=vals[0], typ=vals[1], flags=vals[2], addr=vals[3],
                       offset=vals[4], size=vals[5], link=vals[6], entsize=vals[9]))
    shstr_off = sh[e_shstrndx]['offset']
    for s in sh:
        o = shstr_off + s['nameoff']
        s['name'] = d[o:d.index(b'\0', o)].decode()
    return d, sh

def rela_plt_map(d, sh):
    """got_vaddr -> symbol name from .rela.plt (using sh_link to find dynsym+strtab)."""
    out = {}
    for s in sh:
        if s['typ'] == 4 and s['name'] == '.rela.plt':
            dynsym = sh[s['link']]
            strtab = sh[dynsym['link']]
            for i in range(s['size'] // 24):
                off = s['offset'] + i*24
                r_offset, r_info, _ = struct.unpack_from('<QQq', d, off)
                r_sym = r_info >> 32
                st_name, = struct.unpack_from('<I', d, dynsym['offset'] + r_sym*24)
                o = strtab['offset'] + st_name
                out[r_offset] = d[o:d.index(b'\0', o)].decode()
    return out

def plt_stub_map(d, sh):
    """stub_addr -> (got_vaddr, sym)."""
    rel = rela_plt_map(d, sh)
    sec = {s['name']: s for s in sh}
    plt = sec['.plt']
    md = Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN)
    stubs = {}
    start = None; page = 0
    for ins in md.disasm(d[plt['offset']:plt['offset']+plt['size']], plt['addr']):
        if ins.mnemonic == 'adrp' and ins.op_str.startswith('x16'):
            page = int(ins.op_str.split('#')[1], 16); start = ins.address
        elif ins.mnemonic == 'ldr' and start is not None and ins.op_str.startswith('x17'):
            tail = ins.op_str.split('#')[-1].rstrip(']')
            imm = int(tail, 16) if '#' in ins.op_str else 0
            got = page + imm
            if got in rel:
                stubs[start] = (got, rel[got])
    return stubs

def scan(d, sh, stubs, targets):
    text = [s for s in sh if s['name'] == '.text'][0]
    buf = d[text['offset']:text['offset']+text['size']]
    base = text['addr']
    tgt = {a: sym for a, (g, sym) in stubs.items() if sym in targets}
    hits = []
    for i in range(0, len(buf)-3, 4):
        w, = struct.unpack_from('<I', buf, i)
        op = w >> 26
        if op in (0x25, 0x05):  # BL / B
            imm = w & 0x3ffffff
            if imm & 0x2000000: imm -= 0x4000000
            dst = base + i + imm*4
            if dst in tgt:
                hits.append((base+i, 'bl' if op == 0x25 else 'b', dst, tgt[dst]))
    return hits

def main(path, targets):
    d, sh = load(path)
    stubs = plt_stub_map(d, sh)
    print(f"== {path}")
    for a, (g, s) in sorted(stubs.items()):
        if s in targets:
            print(f"  PLT 0x{a:x} -> GOT 0x{g:x} <{s}>")
    hits = scan(d, sh, stubs, targets)
    print(f"  direct call sites: {len(hits)}")
    for addr, mn, dst, sym in hits:
        print(f"    0x{addr:x} {mn} <{sym}@plt>")
    return hits

if __name__ == '__main__':
    T = ('system','popen','execl','execlp','execle','execv','execvp','execvpe','execve')
    for p in sys.argv[1:]:
        main(p, T)
