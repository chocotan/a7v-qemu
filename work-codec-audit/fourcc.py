#!/usr/bin/env python3
"""Find MP4/codec fourcc constants materialised by movz/movk (+cmp) in an AArch64 asm dump.

Usage: fourcc.py <asm dump> [fourcc ...]
Prints 'addr  insn-sequence  =FOURCC  followed-by: ctx' for every 32-bit build-up
that matches one of the wanted ASCII fourcc values (or every ASCII-looking one).
"""
import re, sys, collections

INSN = re.compile(r'^\s+([0-9a-f]+):\t(.*)$')
MOVZ = re.compile(r'^mov\s+([wx]\d+),\s*#(0x[0-9a-f]+|\d+)$')
MOVK = re.compile(r'^movk\s+([wx]\d+),\s*#(0x[0-9a-f]+|\d+),\s*lsl\s*#(\d+)$')


def ascii4(v):
    b = v.to_bytes(4, 'big')
    if all(0x20 <= c < 0x7f for c in b):
        return b.decode()
    return None


def main():
    path = sys.argv[1]
    want = set(sys.argv[2:])
    cur = {}                      # reg -> (value, start_addr, parts)
    hits = collections.OrderedDict()
    lines = open(path, errors='replace').read().splitlines()
    ctx = collections.deque(maxlen=6)
    for ln in lines:
        m = INSN.match(ln)
        if not m:
            continue
        addr = int(m.group(1), 16)
        txt = m.group(2).strip()
        mm = MOVZ.match(txt)
        if mm:
            cur[mm.group(1)] = (int(mm.group(2), 0), addr, [txt])
            ctx.append(ln)
            continue
        mk = MOVK.match(txt)
        if mk:
            reg, imm, sh = mk.group(1), int(mk.group(2), 0), int(mk.group(3))
            prev = cur.get(reg)
            if prev and prev[1] + 4 * len(prev[2]) == addr:
                val = prev[0] | (imm << sh)
                cur[reg] = (val, prev[1], prev[2] + [txt])
                if sh == 16 or sh == 48:
                    s = ascii4(val & 0xffffffff)
                    if s and (not want or s in want):
                        hits.setdefault((s, prev[1]), prev[2] + [txt])
            else:
                cur.pop(reg, None)
            ctx.append(ln)
            continue
        ctx.append(ln)
    for (s, a), parts in hits.items():
        print(f"0x{a:x}  {s!r}  [{'; '.join(parts)}]")


main()
