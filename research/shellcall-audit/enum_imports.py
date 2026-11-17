#!/usr/bin/env python3
"""Enumerate PLT-relocated shell-call imports (system/popen/exec*/fork/posix_spawn) in an ELF."""
import struct, sys, json

def read_elf(path):
    d = open(path,'rb').read()
    assert d[:4] == b'\x7fELF'
    is64 = d[4] == 2
    e_shoff, = struct.unpack_from('<Q', d, 0x28)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from('<HHH', d, 0x3a)
    secs = []
    for i in range(e_shnum):
        off = e_shoff + i*e_shentsize
        name, typ, flags, addr, offset, size, link, info, align, entsize = struct.unpack_from('<IIQQQQIIQQ', d, off)
        secs.append(dict(nameoff=name, typ=typ, addr=addr, offset=offset, size=size, link=link, entsize=entsize))
    shstr = secs[e_shstrndx]
    def sname(s):
        o = shstr['offset'] + s['nameoff']
        e = d.index(b'\0', o)
        return d[o:e].decode()
    for s in secs:
        s['name'] = sname(s)
    return d, secs

def dynsyms(d, secs):
    """Return list of (symname, symvalue) from .dynsym."""
    out = []
    for s in secs:
        if s['typ'] == 11:  # SHT_DYNSYM
            n = s['size'] // 24
            strtab = secs[s['link']]
            for i in range(n):
                off = s['offset'] + i*24
                st_name, st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from('<IBBHQQ', d, off)
                if st_name:
                    o = strtab['offset'] + st_name
                    e = d.index(b'\0', o)
                    out.append((d[o:e].decode(), st_value))
    return out

def relas(d, secs):
    """Return list of (r_offset, r_type, symname) for .rela.plt and .rela.dyn JMPREL."""
    out = []
    for s in secs:
        if s['typ'] == 4:  # SHT_RELA
            pass
    # find .rela.plt via name, plus dynamic DT_JMPREL
    for s in secs:
        if s['name'] in ('.rela.plt', '.rela.dyn'):
            n = s['size'] // 24
            # symbol table link
            symsec = secs[s['link']]
            strtab = secs[symsec['link']]
            for i in range(n):
                off = s['offset'] + i*24
                r_offset, r_info, r_addend = struct.unpack_from('<QQq', d, off)
                r_sym = r_info >> 32
                r_type = r_info & 0xffffffff
                symname = ''
                if r_sym:
                    soff = symsec['offset'] + r_sym*24
                    st_name, = struct.unpack_from('<I', d, soff)
                    o = strtab['offset'] + st_name
                    e = d.index(b'\0', o)
                    symname = d[o:e].decode()
                out.append((s['name'], r_offset, r_type, symname))
    return out

TARGETS = ('system','popen','pclose','execl','execlp','execle','execv','execvp','execvpe','execve','fexecve',
           'fork','vfork','posix_spawn','posix_spawnp','_exit','wordexp','dlopen')

def main(path):
    d, secs = read_elf(path)
    syms = dynsyms(d, secs)
    imported = [s for s,v in syms if v == 0]
    hits = sorted(set(s for s in imported if s in TARGETS))
    relocs = [r for r in relas(d, secs) if r[3] in TARGETS]
    print(f"== {path}")
    print("dynsym imports matching targets:", hits)
    print("relocations (got entries) matching targets:")
    gotmap = {}
    for secname, r_off, r_type, sym in relocs:
        print(f"  {secname} GOT slot vaddr=0x{r_off:x} type={r_type} -> {sym}")
        gotmap.setdefault(sym, []).append(r_off)
    json.dump(gotmap, open(path.split('/')[-1] + '.got.json','w'))
    # sections for later
    for s in secs:
        if s['name'] in ('.plt','.text','.rodata','.data.rel.ro','.got','.got.plt','.init','.fini'):
            print(f"  sec {s['name']:14s} addr=0x{s['addr']:x} off=0x{s['offset']:x} size=0x{s['size']:x}")

if __name__ == '__main__':
    for p in sys.argv[1:]:
        main(p)
