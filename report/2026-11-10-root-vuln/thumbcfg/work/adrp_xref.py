#!/usr/bin/env python3
"""ADRP-based xref scanner for AArch64 ELF (read-only, linear sweep).

Tracks ADRP page base per register, then records references:
  adrp+add           -> address of a rodata/.data object (string, table)
  adrp+ldr           -> pointer load from .data / .data.rel.ro
  adrp+ldr/str[b/h]  -> direct access to that page offset

Only targets inside the requested set/ranges are reported, together with the
instruction address and the containing function start (from a kuna functions
table when supplied, else the nearest preceding known entry).

Usage: adrp_xref.py ELF [--target 0xADDR]... [--range LO-HI]... \
                        [--func-table JSON] [-o OUT]
"""
import argparse
import bisect
import json

from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM, CS_OP_IMM, CS_OP_REG
from elftools.elf.elffile import ELFFile

ADD_LIKE = {"add", "ldr", "str", "ldrb", "strb", "ldrh", "strh", "ldrsb",
            "ldrsh", "ldrsw", "ldrd", "strd", "ldur", "stur", "ldurb",
            "sturb", "ldurh", "sturh", "ldursw", "prfm"}
KILL = {"ret", "br", "blr", "b"}


def load_section(path, name=".text"):
    with open(path, "rb") as f:
        elf = ELFFile(f)
        sec = elf.get_section_by_name(name)
        return sec["sh_addr"], sec.data()


def scan(path, want, ranges, starts):
    base, data = load_section(path)
    md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
    md.detail = True
    page = {}
    hits = [[] for _ in want]

    def hit(t, ia, kind):
        for i, w in enumerate(want):
            if t == w:
                hits[i].append((ia, kind, t))
        if ranges:
            for i, (lo, hi) in enumerate(ranges):
                if lo <= t < hi:
                    hits[len(want) + i].append((ia, kind, t))

    for ins in md.disasm(data, base):
        m = ins.mnemonic
        ops = ins.operands
        if m == "adrp" and len(ops) == 2 and ops[0].type == CS_OP_REG and ops[1].type == CS_OP_IMM:
            page[ops[0].reg] = ops[1].imm
            continue
        if m in ADD_LIKE and len(ops) >= 2 and ops[0].type == CS_OP_REG:
            src = ops[1]
            src_reg = src.reg if src.type == CS_OP_REG else (
                src.mem.base if src.type == 3 else None)
            if src_reg in page:
                pb = page[src_reg]
                if m == "add" and len(ops) == 3 and ops[2].type == CS_OP_IMM:
                    hit(pb + ops[2].imm, ins.address, "adrp+add")
                elif src.type == 3:
                    off = src.mem.disp
                    hit(pb + off, ins.address, "adrp+" + m)
        if m in KILL:
            page.clear()
        elif m in ("cbz", "cbnz", "tbz", "tbnz"):
            continue
        elif len(ops) and ops[0].type == CS_OP_REG and m not in ("cmp", "cmn", "tst", "str", "stur", "strb", "strh", "strd", "sturb", "sturh"):
            page.pop(ops[0].reg, None)
    return hits, base


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("--target", action="append", default=[])
    ap.add_argument("--range", action="append", default=[])
    ap.add_argument("--func-table")
    ap.add_argument("-o", "--out")
    a = ap.parse_args()

    want = [int(x, 0) for x in a.target]
    ranges = []
    for r in a.range:
        lo, hi = r.split("-")
        ranges.append((int(lo, 0), int(hi, 0)))

    starts = [0]
    if a.func_table:
        d = json.load(open(a.func_table))
        fs = d["functions"] if isinstance(d, dict) else d
        starts = sorted({(f.get("addr") or f.get("address") or f) for f in fs}) or [0]
        starts = [int(s, 0) if isinstance(s, str) else s for s in starts]

    hits, base = scan(a.elf, want, ranges, starts)
    res = {"text_base": hex(base), "targets": {}}
    for i, w in enumerate(want):
        lst = [
            {"insn": hex(ia), "kind": k,
             "fn": hex(starts[bisect.bisect_right(starts, ia) - 1] if starts else 0)}
            for ia, k, _t in hits[i]
        ]
        res["targets"][hex(w)] = lst
    for i, (lo, hi) in enumerate(ranges):
        lst = hits[len(want) + i]
        res["targets"]["range:%s-%s" % (hex(lo), hex(hi))] = [
            {"insn": hex(ia), "kind": k, "target": hex(t),
             "fn": hex(starts[bisect.bisect_right(starts, ia) - 1] if starts else 0)}
            for ia, k, t in lst
        ]
    txt = json.dumps(res, indent=1)
    if a.out:
        open(a.out, "w").write(txt)
    print(txt)


if __name__ == "__main__":
    main()
