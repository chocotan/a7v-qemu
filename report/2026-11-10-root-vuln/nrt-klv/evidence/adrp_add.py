#!/usr/bin/env python3
"""Find ADRP(+ADD) / ADRP(+LDR) references to a list of target VAs in an objdump -d dump.

Read-only helper. Usage: adrp_add.py full.dis 0x37a22f 0x37a979 ...
"""
import re
import sys

ADRP = re.compile(r'^\s*([0-9a-f]+):\s+adrp\s+x(\d+),\s*0x([0-9a-f]+)')
NEXT = re.compile(r'^\s*([0-9a-f]+):\s+(\S+)\s+(.*)$')


def main():
    dump = sys.argv[1]
    targets = {int(t, 16) for t in sys.argv[2:]}
    lines = open(dump, encoding='utf-8', errors='replace').read().splitlines()
    pending = {}  # reg -> (pc, page)
    for ln in lines:
        m = ADRP.match(ln)
        if m:
            pc, reg, page = int(m.group(1), 16), int(m.group(2)), int(m.group(3), 16)
            pending[reg] = (pc, page)
            continue
        m = NEXT.match(ln)
        if not m:
            continue
        pc, op, args = int(m.group(1), 16), m.group(2), m.group(3)
        if op in ('add', 'ldr', 'str'):
            am = re.match(r'x(\d+),\s*x(\d+),\s*#(0x[0-9a-f]+|\d+)', args)
            if am and int(am.group(2)) in pending:
                src_pc, page = pending[int(am.group(2))]
                if pc - src_pc > 16:
                    continue
                addr = page + int(am.group(3), 0)
                if addr in targets:
                    print(f'{pc:#x}\t(adrp {src_pc:#x})\t{op}\t-> {addr:#x}')
                continue
        # any non-adrp write to a tracked reg invalidates
        for r in list(pending):
            if re.search(r'\bx%d\b' % r, ln.split(':', 1)[-1]):
                if not ADRP.match(ln):
                    pending.pop(r, None)


if __name__ == '__main__':
    main()
