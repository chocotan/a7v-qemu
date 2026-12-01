#!/usr/bin/env python3
"""Dump a vtable/pointer table from libmpr.so, resolving R_AARCH64_RELATIVE / ABS64 / GLOB_DAT."""
import sys, struct
from elftools.elf.elffile import ELFFile

PATH = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"

f = open(PATH, "rb")
elf = ELFFile(f)

# build vaddr <-> offset map from LOAD segments
segs = []
for seg in elf.iter_segments():
    if seg.header.p_type == "PT_LOAD":
        segs.append((seg.header.p_vaddr, seg.header.p_vaddr + seg.header.p_memsz,
                     seg.header.p_offset, seg.header.p_filesz,
                     seg.header.p_flags))

def v2o(v):
    for va, vend, off, fsz, _ in segs:
        if va <= v < vend:
            if v - va < fsz:
                return off + (v - va)
            return None  # .bss
    return None

def readable(v):
    for va, vend, off, fsz, _ in segs:
        if va <= v < vend:
            return v - va < fsz
    return False

def o2v(o):
    for va, vend, off, fsz, _ in segs:
        if off <= o < off + fsz:
            return va + (o - off)
    return None

# relocations
rel = {}
for sec in elf.iter_sections():
    if sec.header.sh_type in ("SHT_RELA", "SHT_REL"):
        for r in sec.iter_relocations():
            off = r["r_offset"]
            t = r["r_info_type"]
            rel[off] = (t, r["r_info_sym"], r["r_addend"] if r.is_RELA() else 0)

dynsym = elf.get_section_by_name(".dynsym")
dynstr = elf.get_section_by_name(".dynstr")

def symname(i):
    try:
        s = dynsym.get_symbol(i)
        return s.name or "<local>"
    except Exception:
        return "?"

def rq(v):
    """read 8 bytes at vaddr"""
    o = v2o(v)
    if o is None:
        return None
    f.seek(o)
    b = f.read(8)
    if len(b) < 8:
        return None
    return struct.unpack("<Q", b)[0]

def describe(v):
    o = v2o(v)
    if o is not None and readable(v):
        return ("in-file",)
    return ("?",)

def dump(vstart, n, label=""):
    out = [f"== {label} vaddr=0x{vstart:x} n={n} =="]
    for i in range(n):
        v = vstart + i * 8
        raw = rq(v)
        if raw is None:
            out.append(f"+0x{i*8:03x} 0x{v:x}  <unmapped>")
            continue
        note = ""
        tgt = raw
        if v in rel:
            t, si, add = rel[v]
            if t == 1027:  # R_AARCH64_RELATIVE
                tgt = add
                note = "RELATIVE(+0x%x)" % add
            elif t == 257:  # ABS64
                tgt = raw
                note = "ABS64 sym=%s add=0x%x" % (symname(si), add)
            elif t == 1025:  # GLOB_DAT
                note = "GLOB_DAT %s" % symname(si)
            elif t == 1026:  # JUMP_SLOT
                note = "JUMP_SLOT %s" % symname(si)
            elif t == 1024:  # ABS32
                note = "ABS32 %s" % symname(si)
            else:
                note = "rel_type_%d sym=%s" % (t, symname(si))
        if tgt == 0:
            out.append(f"+0x{i*8:03x} 0x{v:x}  0  {note}")
        else:
            out.append(f"+0x{i*8:03x} 0x{v:x}  0x{tgt:x}  {note}")
    return "\n".join(out)

if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "ptr":
        v = int(sys.argv[2], 0)
        print(f"0x{v:x} -> 0x{rq(v) or 0:x}")
    else:
        vs = int(sys.argv[1], 0)
        n = int(sys.argv[2], 0)
        print(dump(vs, n, sys.argv[3] if len(sys.argv) > 3 else ""))
