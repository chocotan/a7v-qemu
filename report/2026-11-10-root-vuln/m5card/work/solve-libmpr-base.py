#!/usr/bin/env python3
"""Solve libmpr.so load base B from A7M5 WBI snapshot (relocation diff-signature).

Method: R_AARCH64_RELATIVE slots in memory hold B+addend; consecutive slot
diffs are addend diffs (B cancels) -> B-independent fingerprint. Match run in
snapshot, then B = mem_value - addend. Verified 688/688 slots.
Result (2026-11-17): B = 0x7f5f544000; link_map at sec375+0x1d0 confirms
l_ld = B + 0x426dc0. See analyze-wbi.md for full context."""
import json, struct, sys, glob, os
import numpy as np

LIB = '/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so'
DEC = '/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/research/wbi/decoded'

def relative_relocs(lib):
    (etype, machine, ver, entry, phoff, shoff, flags, ehsize, phentsize, phnum,
     shentsize, shnum, shstrndx) = struct.unpack_from('<HHIQQQIHHHHHH', lib, 16)
    rels = []
    for i in range(shnum):
        b = shoff + i*shentsize
        name, stype, sflags, addr, offv, size = struct.unpack_from('<IIQQQQ', lib, b)
        if stype != 4: continue  # SHT_RELA
        for j in range(size//24):
            r_off, r_info, r_add = struct.unpack_from('<QQq', lib, offv + j*24)
            if (r_info & 0xffffffff) == 1027: rels.append((r_off, r_add))
    rels.sort(); return rels

def runs(rels, minlen=6):
    out, cur = [], [rels[0]]
    for r in rels[1:]:
        if r[0] == cur[-1][0] + 8: cur.append(r)
        else:
            if len(cur) >= minlen: out.append(cur)
            cur = [r]
    if len(cur) >= minlen: out.append(cur)
    return out

def main():
    lib = open(LIB, 'rb').read()
    rels = relative_relocs(lib)
    run = max(runs(rels), key=len)          # longest consecutive run
    adds = [a for _, a in run[:10]]
    sig = [adds[i+1]-adds[i] for i in range(6)]
    print('fingerprint diffs:', sig)
    for fn in sorted(glob.glob(os.path.join(DEC, 'section-*.bin'))):
        raw = open(fn, 'rb').read()
        if len(raw) < 64: continue
        arr = np.frombuffer(raw, dtype='<u8')
        diff = np.diff(arr.astype(np.int64))
        m = np.ones(len(arr)-6, dtype=bool)
        for k in range(6):
            m &= diff[k:len(arr)-6+k] == sig[k]
        for i in np.nonzero(m)[0]:
            B = int(arr[i]) - adds[0]
            print('MATCH %s +0x%x -> B = 0x%x' % (os.path.basename(fn), int(i)*8, B))

if __name__ == '__main__':
    main()
