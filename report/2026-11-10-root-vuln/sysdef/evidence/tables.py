#!/usr/bin/env python3
"""libSysDef.so 静态数据表解析（只读，不修改原件）。

表来源：dynsym，全部为 OBJECT 导出符号。
  _ZN3MWF6MwfTbl8m_objTblE    .data.rel.ro 0x2d698  1056 B
  _ZN3MWF6MwfTbl8m_pinTblE    .data.rel.ro 0x2dab8   288 B
  _ZN3MWF6MwfTbl9m_cateTblE   .data.rel.ro 0x2dbd8   528 B
  _ZN7DefRsrc10scm_refTblE    .rodata      0x18ac   0x1a884 B
  _ZN6DefInh9sm_refTblE       .data        0x2e020  0x5a4700 B
"""
import struct, sys, collections

P = sys.argv[1] if len(sys.argv) > 1 else \
    'final/a7m5-qemu/runtime/original-usr/lib/libSysDef.so'
d = open(P, 'rb').read()

# 两个 PT_LOAD：
#   R E  0x000000-0x01cbf0 -> vaddr 0x0      (vaddr == 文件偏移)
#   RW   0x01d688-0x5c2720 -> vaddr 0x2d688  (delta 0x10000)
# 所以 .data.rel.ro / .data / .rodata 各自需要按所属段换算。
SEGS = [(0x000000, 0x0, 0x01cbf0), (0x01d688, 0x2d688, 0x5a5098)]


def foff(va):
    for off, vaddr, sz in SEGS:
        if vaddr <= va < vaddr + sz:
            return off + (va - vaddr)
    raise ValueError(f'vaddr {va:#x} 不落在任何 PT_LOAD 的可寻址范围')


def cstr(va):
    off = foff(va)
    e = d.index(b'\0', off)
    return d[off:e].decode('latin1')


def objtbl(va, size):
    print(f'\n== m_objTbl @{va:#x} size={size} (24B/entry) ==')
    recs = []
    for i in range(0, size, 24):
        idv, p1, p2 = struct.unpack_from('<I4xQQ', d, foff(va + i))
        recs.append((i // 24, idv, cstr(p1), cstr(p2)))
    for i, idv, n1, n2 in recs:
        print(f'  [{i:2d}] id={idv:#06x} {n1!r} {n2!r}')
    return recs


def cate(va, size):
    print(f'\n== m_cateTbl @{va:#x} size={size} (16B/entry: u32 id, pad, char* name) ==')
    for i in range(0, size, 16):
        idv, p1 = struct.unpack_from('<I4xQ', d, foff(va + i))
        print(f'  [{i//16:2d}] id={idv:#06x} {cstr(p1) if p1 else "<null>"!r}')


def pin(va, size):
    print(f'\n== m_pinTbl @{va:#x} size={size} (24B/entry) ==')
    for i in range(0, size, 24):
        idv, p1, p2 = struct.unpack_from('<I4xQQ', d, foff(va + i))
        print(f'  [{i//24:2d}] id={idv:#06x} {cstr(p1)!r} {cstr(p2)!r}')


def scm(va, size):
    n = size // 202
    print(f'\n== scm_refTbl @{va:#x} size={size} -> {n} 记录 x 202B ==')
    print('   记录布局: u16[101] rsrcMgr 条目; [200]=rsrcMgrCount(u8); [201]=pad')
    counts = collections.Counter()
    mgr_hi = 0
    bad = []
    for r in range(n):
        base = foff(va + r * 202)
        cnt = d[base + 200]
        counts[cnt] += 1
        if cnt > 101:
            bad.append((r, cnt))
        for k in range(101):
            v = struct.unpack_from('<H', d, base + k * 2)[0]
            mgr_hi = max(mgr_hi, v & 0x7ff)
    print('   count 分布 (count:记录数):', dict(sorted(counts.items())[:12]), '...')
    print('   count>101 (会跨记录读) 的记录:', bad or '无')
    print('   max rsrcMgrId(11bit) =', mgr_hi)


def sm(va, size):
    print(f'\n== sm_refTbl @{va:#x} size={size} -> {size//764} 记录 x 764B ==')
    print('   记录布局: u32[191] 抑制因子位掩码（libMWF 以 0x2fc 步长索引）')
    nz = 0
    bits = 0
    for r in range(size // 764):
        w = struct.unpack_from('<191I', d, foff(va + r * 764))
        if any(w):
            nz += 1
            bits += sum(bin(x).count('1') for x in w)
    print(f'   非零记录 = {nz} / {size//764} ; 置位总数 = {bits}')


if __name__ == '__main__':
    objtbl(0x2d698, 1056)
    pin(0x2dab8, 288)
    cate(0x2dbd8, 528)
    scm(0x18ac, 0x1a884)
    sm(0x2e020, 0x5a4700)
