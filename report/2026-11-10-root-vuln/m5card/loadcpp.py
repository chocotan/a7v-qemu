"""加载 libstdc++ 到 unicorn 并把 libmpr 的 C++ GOT 绑到真实现。"""
import struct
from unicorn import *
from unicorn.arm64_const import *
from elftools.elf.elffile import ELFFile

LIBSTDCPP = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/aarch64-linux-gnu/libstdc++.so.6.0.28"
CPP_BASE = 0x3000000000   # 192GB 处, 避开现有映射

def load_cpp(uc, stubs_impl, log=print):
    """stubs_impl: {symname: callable(uc)->代码地址} 提供 libc 级桩(memcpy/malloc/...)
    返回 (exports, und) — exports: {symname: addr}"""
    with open(LIBSTDCPP, "rb") as f:
        elf = ELFFile(f)
        # 1) 映射段
        for ph in elf.iter_segments():
            if ph["p_type"] != "PT_LOAD": continue
            vaddr, memsz, filesz = ph["p_vaddr"], ph["p_memsz"], ph["p_filesz"]
            lo = CPP_BASE + (vaddr & ~0xFFF)
            size = (((vaddr + memsz + 0xFFF) & ~0xFFF) - (vaddr & ~0xFFF))
            try: uc.mem_map(lo, size, UC_PROT_ALL)
            except UcError: pass
            data = ph.data()[:filesz]
            if data: uc.mem_write(CPP_BASE + vaddr, data)
        # 2) 动态符号表
        dynsym = elf.get_section_by_name(".dynsym")
        exports = {}
        for sym in dynsym.iter_symbols():
            if sym["st_value"] and sym.name:
                exports[sym.name] = CPP_BASE + sym["st_value"]
        # 3) 重定位
        und = {}
        for secname in (".rela.dyn", ".rela.plt"):
            sec = elf.get_section_by_name(secname)
            if sec is None: continue
            for r in sec.iter_relocations():
                off, t = CPP_BASE + r["r_offset"], r["r_info_type"]
                if t == 1027:
                    uc.mem_write(off, (CPP_BASE + r["r_addend"]).to_bytes(8, "little"))
                elif t in (1025, 1026):
                    sym = dynsym.get_symbol(r["r_info_sym"])
                    if sym["st_shndx"] == "SHN_UNDEF":
                        und[off] = sym.name
                    else:
                        uc.mem_write(off, (CPP_BASE + sym["st_value"]).to_bytes(8, "little"))
    return exports, und
