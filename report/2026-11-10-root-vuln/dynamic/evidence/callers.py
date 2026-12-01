#!/usr/bin/env python3
"""扫描 libmpr.so .text，列出对给定函数入口的 bl/b 调用点（只读）。"""
import sys
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
from elftools.elf.elffile import ELFFile

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
TARGETS = {0x33448c: "getImageInfo(0x33448c)", 0x336f94: "getAreaMultiList(0x336f94)",
           0x33a02c: "HEIF analyze(0x33a02c)", 0x32a158: "getFixInfo(0x32a158)",
           0x331234: "getGridComponentNum(0x331234)", 0x3333a4: "getExtent(0x3333a4)"}

with open(LIB, "rb") as f:
    elf = ELFFile(f)
    text = elf.get_section_by_name(".text")
    base = text["sh_addr"]
    data = text.data()
md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
md.detail = True
found = {}
for ins in md.disasm(data, base):
    if ins.mnemonic in ("bl", "b") and ins.operands and ins.operands[0].type == 2:
        tgt = ins.operands[0].imm
        if tgt in TARGETS:
            found.setdefault(tgt, []).append((ins.address, ins.mnemonic))
for t, name in sorted(TARGETS.items()):
    hits = found.get(t, [])
    print("%-32s callers=%d  %s" % (name, len(hits),
          ", ".join("%#x(%s)" % (a, m) for a, m in hits[:12])))
