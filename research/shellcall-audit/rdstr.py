#!/usr/bin/env python3
"""Read C strings at vaddrs. Usage: rdstr.py <elf> <vaddr>..."""
import struct, sys

def load(path):
    d = open(path,'rb').read()
    e_shoff, = struct.unpack_from('<Q', d, 0x28)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from('<HHH', d, 0x3a)
    sh = []
    for i in range(e_shnum):
        off = e_shoff + i*e_shentsize
        v = struct.unpack_from('<IIQQQQIIQQ', d, off)
        sh.append(dict(nameoff=v[0], typ=v[1], addr=v[3], offset=v[4], size=v[5]))
    o = sh[e_shstrndx]['offset']
    for s in sh:
        p = o + s['nameoff']
        s['name'] = d[p:d.index(b'\0', p)].decode()
    return d, sh

def v2o(sh, v):
    for s in sh:
        if s['addr'] and s['addr'] <= v < s['addr']+s['size'] and s['typ'] != 8:
            return s['offset'] + (v - s['addr'])
    return None

def main():
    d, sh = load(sys.argv[1])
    for a in sys.argv[2:]:
        v = int(a, 16)
        off = v2o(sh, v)
        if off is None:
            print(f"0x{v:x}: <unmapped>")
            continue
        e = d.find(b'\0', off, off+400)
        raw = d[off:e] if e >= 0 else d[off:off+400]
        print(f"0x{v:x}: {raw!r}")

main()
