#!/usr/bin/env python3
"""Index ADRP+ADD(PAGE) string references in an AArch64 ELF and answer queries.

Usage:
  xrefs.py build <elf> <out.json>       # build index
  xrefs.py find  <out.json> <needle>    # substring search over referenced strings
  xrefs.py at    <out.json> <vaddr>     # all refs to an address
"""
import json, struct, sys
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN
from capstone.arm64 import ARM64_OP_REG, ARM64_OP_IMM, ARM64_OP_MEM


def sections(path):
    d = open(path, 'rb').read()
    e_shoff, = struct.unpack_from('<Q', d, 0x28)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from('<HHH', d, 0x3a)
    sh = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        v = struct.unpack_from('<IIQQQQIIQQ', d, off)
        sh.append(dict(idx=i, nameoff=v[0], typ=v[1], addr=v[3], offset=v[4], size=v[5]))
    so = sh[e_shstrndx]['offset']
    for s in sh:
        p = so + s['nameoff']
        s['name'] = d[p:d.index(b'\0', p)].decode()
    return d, sh


def v2o(sh, v):
    for s in sh:
        if s['addr'] and s['addr'] <= v < s['addr'] + s['size'] and s['typ'] != 8:
            return s['offset'] + (v - s['addr'])
    return None


def cstr(d, sh, v, maxlen=200):
    o = v2o(sh, v)
    if o is None:
        return None
    e = d.find(b'\0', o, o + maxlen)
    if e < 0:
        return None
    b = d[o:e]
    if len(b) < 2:
        return None
    try:
        s = b.decode('utf-8')
    except Exception:
        return None
    if all(32 <= ord(c) < 127 for c in s):
        return s
    return None


def build(path, out):
    d, sh = sections(path)
    text = [s for s in sh if s['name'] == '.text'][0]
    md = Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN)
    md.detail = True
    adrp = {}          # reg -> page base
    refs = []          # (insn_addr, target, string|None)
    code = d[text['offset']:text['offset'] + text['size']]
    for ins in md.disasm(code, text['addr']):
        ops = ins.operands
        if ins.id == 0:
            continue
        m = ins.mnemonic
        if m == 'adrp' and len(ops) == 2 and ops[0].type == ARM64_OP_REG:
            adrp[ins.reg_name(ops[0].reg)] = ops[1].imm
        elif m == 'add' and len(ops) == 3 and ops[1].type == ARM64_OP_REG and ops[2].type == ARM64_OP_IMM:
            base = adrp.get(ins.reg_name(ops[1].reg))
            if base is not None and ops[2].imm < 0x100000:
                tgt = base + ops[2].imm
                refs.append((ins.address, tgt, cstr(d, sh, tgt)))
        elif m in ('ldr', 'ldrb', 'ldrh', 'ldrsw') and len(ops) == 2 and ops[1].type == ARM64_OP_MEM:
            base = adrp.get(ins.reg_name(ops[1].mem.base))
            if base is not None and ops[1].mem.index == 0:
                tgt = base + ops[1].mem.disp
                refs.append((ins.address, tgt, cstr(d, sh, tgt)))
    json.dump([[a, t, s] for a, t, s in refs], open(out, 'w'))
    print(f"{len(refs)} string refs -> {out}")


def main():
    cmd = sys.argv[1]
    if cmd == 'build':
        build(sys.argv[2], sys.argv[3])
        return
    refs = json.load(open(sys.argv[2]))
    if cmd == 'find':
        needles = sys.argv[3:]
        for a, t, s in refs:
            if s and any(n.lower() in s.lower() for n in needles):
                print(f"0x{a:x} -> 0x{t:x}  {s!r}")
    elif cmd == 'at':
        v = int(sys.argv[3], 16)
        for a, t, s in refs:
            if t == v:
                print(f"0x{a:x} -> {s!r}")


main()
