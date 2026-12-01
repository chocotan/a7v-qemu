#!/usr/bin/env python3
"""Upward call-graph walker over an objdump -d dump of libmpr.so.

Read-only helper. Uses: function starts (kuna functions), dynamic symbol names
(objdump -T), and PLT stub labels emitted by objdump.
"""
import bisect
import re
import sys

DUMP = sys.argv[1]
FUNCS = sys.argv[2]
SYMS = sys.argv[3]
ROOTS = [int(x, 16) for x in sys.argv[4:]]

BRANCH = re.compile(r'^\s*([0-9a-f]+):\s+(?:bl|b)\s+([0-9a-f]+)\s')
PLTLBL = re.compile(r'^([0-9a-f]+) <(.+)@plt>:')


def load():
    starts, names = [], {}
    for ln in open(FUNCS, encoding='utf-8', errors='replace'):
        m = re.match(r'(0x[0-9a-f]+)\s+(\S+)', ln)
        if m:
            a = int(m.group(1), 16)
            starts.append(a)
            names[a] = m.group(2)
    starts.sort()
    # plt stub -> symbol
    plt = {}
    callers = {}
    for ln in open(DUMP, encoding='utf-8', errors='replace'):
        m = PLTLBL.match(ln)
        if m:
            plt[m.group(2)] = int(m.group(1), 16)
            continue
        m = BRANCH.match(ln)
        if m:
            callers.setdefault(int(m.group(2), 16), []).append(int(m.group(1), 16))
    import json
    sym = {int(k,16):v for k,v in json.load(open(sys.argv[3]+'.json')).items()}
    for ln in []:
        f = ln.split()
        if len(f) >= 6 and f[1] in ('g', 'w', 'gi', 'wi'):
            try:
                sym[int(f[0], 16)] = f[5] if len(f) > 5 else f[-1]
            except ValueError:
                pass
    return starts, names, plt, callers, sym


def containing(starts, pc):
    i = bisect.bisect_right(starts, pc) - 1
    return starts[i] if i >= 0 else None


def main():
    starts, names, plt, callers, sym = load()
    seen = set()
    frontier = [(r, 0) for r in ROOTS]
    while frontier:
        pc, depth = frontier.pop(0)
        fn = containing(starts, pc)
        if fn is None:
            print(f'{"  " * depth}{pc:#x}: <no function start>')
            continue
        key = (fn, depth)
        if key in seen:
            continue
        seen.add(key)
        nm = sym.get(fn) or names.get(fn, '?')
        print(f'{"  " * depth}{pc:#x} in {fn:#x} {nm}  depth={depth}')
        if depth >= 8:
            continue
        for symname, stub in plt.items():
            if stub and sym.get(fn) == symname or names.get(fn, '').replace('(sub_', '') == '':
                pass
        stub = plt.get(nm)
        if stub:
            for c in callers.get(stub, []):
                frontier.append((c, depth + 1))
        else:
            # not exported through PLT: direct internal callers
            for c in callers.get(fn, []):
                frontier.append((c, depth + 1))


if __name__ == '__main__':
    main()
