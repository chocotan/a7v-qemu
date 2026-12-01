#!/usr/bin/env python3
"""WBI 快照: 交叉验证 wbi_find_ring.py 的否定结论, 并解读 ftyp 命中。

A. 快照里所有 glibc mmap chunk (size 字段 IS_MMAPPED 位置位, 页对齐, size 为页倍数) 的尺寸分布
   → 若存在 2MB 级 chunk 但没有 0x201002, 说明环可能用了别的尺寸; 若完全没有大 chunk, 说明
     快照对匿名 mmap 映射的保存有缺口, "环不在"就不能推出"没在播放"。
B. 连续已保存物理区间 (把相邻节并起来) 的最大长度 → 能否容纳一个 2MB 环。
C. ftyp 命中的上下文 → 是完整 MP4 文件映射 (回放/索引) 还是别的。
D. sec102 +0x6c000 那个"chunk 头"的上下文。
"""
import json, struct, os, collections

DEC = os.environ.get('WBI_DEC', 'final/a7m5-qemu/runtime/research/wbi/decoded')
L = json.load(open(os.path.join(DEC, 'layout.json')))
secs = sorted(L['sections'], key=lambda s: s['physical'])
cache = {}
def raw(s):
    if s['index'] not in cache:
        cache[s['index']] = open(os.path.join(DEC, s['decoded_file']), 'rb').read()
    return cache[s['index']]

# ---------- A. 所有 glibc mmap chunk ----------
print('[A] 快照内 glibc mmap chunk (size 低 2 位 = 0b10, size 为 4K 倍数, 0x1000 < size <= 0x8000000)')
hist = collections.Counter(); big = []
for s in secs:
    d = raw(s); n = len(d) // 8
    for i in range(1, n):
        v, = struct.unpack_from('<Q', d, i * 8)
        if (v & 3) == 2 and (v & ~3) % 0x1000 == 0 and 0x1000 < (v & ~3) <= 0x8000000:
            hist[v & ~3] += 1
            if (v & ~3) >= 0x100000:
                big.append((s['index'], i * 8 - 8, s['physical'] + i * 8 - 8, v & ~3))
print('   chunk 尺寸直方图 (size: count), 前 20:')
for k, c in sorted(hist.items())[:20]:
    print('     0x%07x: %d' % (k, c))
print('   >= 1MB 的 chunk: %d 个' % len(big))
for b in big[:25]:
    print('     sec %4d +0x%06x phys 0x%09x size 0x%x' % b)
print('   是否出现 0x201000 (2MB 环应取的尺寸): %s' % ('是' if 0x201000 in hist else '否'))

# ---------- B. 连续已保存区间 ----------
print('\n[B] 把物理相邻的节合并后的连续区间')
runs = []; cur = [secs[0]]
for s in secs[1:]:
    if s['physical'] == cur[-1]['physical'] + cur[-1]['bytes']:
        cur.append(s)
    else:
        runs.append(cur); cur = [s]
runs.append(cur)
lens = sorted((((r[-1]['physical'] + r[-1]['bytes']) - r[0]['physical'], r[0]['physical'], r[0]['index'], r[-1]['index']) for r in runs), reverse=True)
print('   区间数 %d; 最长 12 个 (bytes, phys, first_sec, last_sec):' % len(runs))
for x in lens[:12]:
    print('     0x%09x  phys 0x%09x  sec %d..%d' % x)
print('   能容纳 2MB 环 (>=0x201000) 的区间: %d 个' % sum(1 for x in lens if x[0] >= 0x201000))

# ---------- C. ftyp 上下文 ----------
print('\n[C] "ftyp" 命中上下文')
for s in secs:
    d = raw(s)
    i = d.find(b'ftyp')
    while i != -1:
        base = i - 4
        if base >= 0:
            sz, = struct.unpack_from('>I', d, base)
            brand = d[i + 4:i + 8]
            nxt = d[i + 8:i + 40]
            print('   sec %4d +0x%06x phys 0x%09x  box_size=0x%x brand=%r  后续=%r' % (
                s['index'], base, s['physical'] + base, sz, brand, nxt))
            print('        节范围 phys 0x%09x..0x%09x (%d B); ftyp 距节尾 %d B' % (
                s['physical'], s['physical'] + s['bytes'], s['bytes'], s['bytes'] - base))
        i = d.find(b'ftyp', i + 1)

# ---------- D. sec102 可疑 chunk 头 ----------
print('\n[D] sec 102 +0x6c000 上下文 (第一轮唯一 chunk 头命中)')
s = [x for x in secs if x['index'] == 102][0]
d = raw(s); off = 0x6c000
for k in range(-4, 6):
    q, = struct.unpack_from('<Q', d, off + k * 8)
    print('   %+3d: 0x%016x' % (k * 8, q))
print('   节 102: phys 0x%09x, %d B' % (s['physical'], s['bytes']))
