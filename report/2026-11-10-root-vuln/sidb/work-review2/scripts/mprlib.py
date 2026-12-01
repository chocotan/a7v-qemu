#!/usr/bin/env python3
"""Common helpers: load libmpr.so, build PLT map, disasm. v2 (section-name based)."""
import struct
from capstone import *

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
data = open(LIB, "rb").read()

e_shoff = struct.unpack_from("<Q", data, 0x28)[0]
e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 0x3a)

secs = {}  # name -> (type, addr, offset, size, link, entsize)
shstr_off = struct.unpack_from("<Q", data, e_shoff + e_shstrndx*e_shentsize + 0x18)[0]
for i in range(e_shnum):
    o = e_shoff + i * e_shentsize
    sh_name, sh_type, _, sh_addr, sh_offset, sh_size, sh_link, sh_entsize = struct.unpack_from("<IIQQQQII", data, o)
    end = data.index(b"\0", shstr_off + sh_name)
    nm = data[shstr_off + sh_name:end].decode()
    secs[nm] = (sh_type, sh_addr, sh_offset, sh_size, sh_link, sh_entsize)

loads = []
e_phoff, e_phentsize, e_phnum = struct.unpack_from("<Q", data, 0x20)[0], struct.unpack_from("<H", data, 0x36)[0], struct.unpack_from("<H", data, 0x38)[0]
for i in range(e_phnum):
    off = e_phoff + i * e_phentsize
    p_type, p_flags, p_offset, p_vaddr, _, p_filesz, p_memsz, _ = struct.unpack_from("<IIQQQQQQ", data, off)
    if p_type == 1:
        loads.append((p_vaddr, p_offset, p_filesz, p_memsz, p_flags))

def v2o(v):
    for va, off, fsz, msz, fl in loads:
        if va <= v < va + fsz:
            return off + (v - va)
    return None

# dynsym
ds = secs[".dynsym"]; st = secs[secs[".dynsym"][4] and ".dynstr" or ".dynstr"]
strtab = secs[".dynstr"]
dynsyms = []  # (name, value)
for j in range(ds[3] // 24):
    so = ds[2] + j*24
    st_name, st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from("<IBBHQQ", data, so)
    end = data.index(b"\0", strtab[2] + st_name)
    nm = data[strtab[2] + st_name:end].decode()
    dynsyms.append((nm, st_value))
dyn = {}
for nm, v in dynsyms:
    if v:
        dyn.setdefault(nm, v)
sym_by_idx = {i: dynsyms[i] for i in range(len(dynsyms))}

# .rela.plt -> PLT stub map: stub i at .plt_addr + 32 + i*16
plt_map = {}
rp = secs[".rela.plt"]
plt_base = secs[".plt"][1]
for j in range(rp[3] // 24):
    r_off, r_info, r_add = struct.unpack_from("<QQq", data, rp[2] + j*24)
    symidx = r_info >> 32
    plt_map[plt_base + 32 + j*16] = sym_by_idx[symidx][0]

# all rela -> got slot -> symbol
got2sym = {}
for rn in (".rela.dyn", ".rela.plt"):
    if rn not in secs: continue
    r = secs[rn]
    for j in range(r[3] // 24):
        r_off, r_info, r_add = struct.unpack_from("<QQq", data, r[2] + j*24)
        symidx = r_info >> 32
        if symidx:
            got2sym[r_off] = sym_by_idx[symidx][0]

md = Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN)
val2sym = {}
for nm, v in dyn.items():
    val2sym.setdefault(v, nm)

def disasm(start, size):
    o = v2o(start)
    out = []
    for ins in md.disasm(data[o:o+size], start):
        extra = ""
        if "#0x" in ins.op_str and ins.mnemonic in ("bl", "b"):
            tgt = int(ins.op_str.split("#")[1].split(",")[0], 16)
            if tgt in plt_map:
                extra = f"   → {plt_map[tgt]}"
            elif tgt in val2sym:
                extra = f"   → {val2sym[tgt]}"
        out.append((ins.address, ins.mnemonic, ins.op_str, extra))
    return out

def print_disasm(start, size):
    for a, m, o, e in disasm(start, size):
        print(f"0x{a:x}  {m:<10} {o}{e}")

if __name__ == "__main__":
    print(f"PLT entries: {len(plt_map)}")
    for a, n in sorted(plt_map.items()):
        if any(x in n for x in ("alloc", "map", "free", "strn", "system", "read", "write", "open", "chk", "mprotect", "mremap")):
            print(f"  plt 0x{a:x} {n}")
