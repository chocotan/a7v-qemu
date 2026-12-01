#!/usr/bin/env python3
"""Offline Capstone cross-check for the SIDB closure review."""
from collections import defaultdict
from pathlib import Path
import sys

from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN
from capstone.arm64 import ARM64_OP_IMM
from elftools.elf.elffile import ELFFile
from elftools.elf.relocation import RelocationSection

ROOT = Path(__file__).resolve().parents[6]
LIB = ROOT / "final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
OUT = Path(__file__).with_name("verified-disasm.txt")
FUNCS = {
    "FindNextIndex": (0x1E9CD0, 128),
    "SetBitmap": (0x1E9CB0, 32),
    "CreateStringRecord": (0x1F2248, 660),
    "CreateArrayBinaryRecord": (0x1F2DCC, 712),
    "Init": (0x1F3A9C, 1008),
    "Load": (0x20E65C, 2608),
    "CreateDBFile_config": (0x20F08C, 1824),
    "Unload": (0x1EB5E8, 412),
    "Flush": (0x2213E0, 1368),
}
ALLOC_NAMES = {
    "malloc", "calloc", "realloc", "free", "mmap", "mmap64", "mremap",
    "posix_memalign", "aligned_alloc", "valloc", "pvalloc", "sbrk", "brk",
}

with LIB.open("rb") as f:
    elf = ELFFile(f)
    loads = [p for p in elf.iter_segments() if p["p_type"] == "PT_LOAD"]
    dynsym = elf.get_section_by_name(".dynsym")
    symbols = defaultdict(list)
    for sym in dynsym.iter_symbols():
        if sym.name:
            symbols[sym.name].append(sym)
    by_addr = defaultdict(list)
    for sym in dynsym.iter_symbols():
        if sym["st_value"] and sym["st_info"]["type"] == "STT_FUNC":
            by_addr[sym["st_value"]].append(sym.name)
    relaplt = elf.get_section_by_name(".rela.plt")
    plt_base = elf.get_section_by_name(".plt")["sh_addr"]
    plt_names = {}
    got_names = {}
    for i, rel in enumerate(relaplt.iter_relocations()):
        sym = dynsym.get_symbol(rel["r_info_sym"])
        plt_names[plt_base + 32 + i * 16] = sym.name
        got_names[rel["r_offset"]] = sym.name
    for sec in elf.iter_sections():
        if isinstance(sec, RelocationSection) and sec.name != ".rela.plt":
            for rel in sec.iter_relocations():
                if rel["r_info_sym"]:
                    got_names[rel["r_offset"]] = dynsym.get_symbol(rel["r_info_sym"]).name

    def read_va(addr, size):
        for seg in loads:
            start = seg["p_vaddr"]
            if start <= addr and addr + size <= start + seg["p_filesz"]:
                f.seek(seg["p_offset"] + addr - start)
                return f.read(size)
        raise ValueError(f"unmapped file range {addr:#x}+{size:#x}")

    md = Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN)
    md.detail = True

    def disasm(addr, size):
        return list(md.disasm(read_va(addr, size), addr))

    def label(target):
        if target in plt_names:
            return f"PLT:{plt_names[target]}"
        if target in by_addr:
            return "|".join(by_addr[target])
        return ""

    lines = [
        f"library={LIB}",
        f"capstone=5.0.7; functions={len(FUNCS)}",
        "=== selected dynamic symbols ===",
    ]
    for name in (
        "malloc", "calloc", "realloc", "mmap", "mremap", "posix_memalign",
        "system", "strnlen", "__strncpy_chk", "Fsys_Read", "__stack_chk_guard",
    ):
        lines.append(f"{name}: defined={name in symbols}")
        for got, symname in sorted(got_names.items()):
            if symname == name or symname.startswith(name + "@"):
                lines.append(f"  relocation={got:#x} -> {symname}")

    for name, (addr, size) in FUNCS.items():
        lines += ["", f"===== {name} @ {addr:#x} ({size} bytes) ====="]
        for ins in disasm(addr, size):
            suffix = ""
            if ins.mnemonic in ("bl", "b") and ins.operands and ins.operands[0].type == ARM64_OP_IMM:
                target = ins.operands[0].imm
                text = label(target)
                if text:
                    suffix = f" ; {text}"
            lines.append(f"{ins.address:08x}: {ins.bytes.hex():8s}  {ins.mnemonic:8s} {ins.op_str}{suffix}")

    text = elf.get_section_by_name(".text")
    text_ins = disasm(text["sh_addr"], text["sh_size"])
    ranges = sorted(
        (sym["st_value"], sym["st_value"] + sym["st_size"], sym.name)
        for sym in dynsym.iter_symbols()
        if sym["st_info"]["type"] == "STT_FUNC" and sym["st_size"]
    )

    def owner(addr):
        # The SIDB region is dense enough that a linear scan remains small and deterministic.
        candidates = [name for lo, hi, name in ranges if lo <= addr < hi]
        return "|".join(candidates) if candidates else "<unknown>"

    calls = defaultdict(list)
    all_direct_calls = defaultdict(list)
    for ins in text_ins:
        if ins.mnemonic != "bl" or not ins.operands or ins.operands[0].type != ARM64_OP_IMM:
            continue
        target = ins.operands[0].imm
        if target in plt_names:
            name = plt_names[target]
            all_direct_calls[name].append(ins.address)
            base = name.split("@")[0]
            if base in ALLOC_NAMES:
                calls[base].append(ins.address)
    lines += ["", "===== direct allocator calls in the entire .text ====="]
    for name in sorted(ALLOC_NAMES):
        sites = calls.get(name, [])
        lines.append(f"{name}: total={len(sites)}")
        for site in sites:
            in_sidb = 0x1E9000 <= site < 0x223000
            lines.append(f"  {site:#x} owner={owner(site)} sidb_region={in_sidb}")
    lines += ["", "===== direct mmap/mremap/realloc call owners ====="]
    for name in ("mmap", "mmap64", "mremap", "realloc"):
        for site in all_direct_calls.get(name, []):
            lines.append(f"{name} {site:#x} {owner(site)}")

    lines += ["", "===== instructions referencing gp_db GOT slot 0x4275e0 (backward adrp match) ====="]
    for i, later in enumerate(text_ins):
        if "#0x5e0]" not in later.op_str:
            continue
        base_reg = later.op_str.split("[", 1)[1].split(",", 1)[0].strip()
        for ins in reversed(text_ins[max(0, i - 24):i]):
            if ins.mnemonic == "adrp" and ins.op_str == f"{base_reg}, #0x427000":
                lines.append(f"  adrp={ins.address:#x}; ref={later.address:#x}: {later.mnemonic} {later.op_str}; owner={owner(later.address)}")
                break

    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT} ({len(lines)} lines)")
