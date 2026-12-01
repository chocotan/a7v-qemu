#!/usr/bin/env python3
"""在 A7M5 WBI 快照里搜 XavcsMovieReader 的 2MB 环形缓冲, 回答"环后面那块映射是什么"。

背景 (见 ../2026-11-26-ringbuf-mmap-recheck/README.md §6):
  - 环 = operator new[](0x200000) @ libmpr 0x15b0c8 / 0x15d4c4 / 0x15d4d8
  - sbin/init: MALLOC_MMAP_THRESHOLD_=131072 ⇒ 2MB 必走 glibc mmap, chunk 头 size 带 IS_MMAPPED(2)
  - glibc mmap chunk: [prev_size=0][size = (0x200000 + 0x10) | 2 = 0x200012]? 还是 0x200002?
    → 两种都搜, 由命中结果判定, 不预设。
  - RingBuffer 对象: [+0]=base 指针, [+8]=u32 size, [+0xc..0x17] 清零 (Init: stp xzr,[x19,#0xc])

快照结构: 1225 节, 每节带物理地址, 节之间不连续 (只存非空闲页)。
⚠ 无页表: 物理→用户态 VA 只能靠指针反推。本脚本输出物理地址, VA 另行求解。

只读。输出写到 stdout, 由调用方重定向。
"""
import json, struct, os, sys

DEC = os.environ.get('WBI_DEC', 'final/a7m5-qemu/runtime/research/wbi/decoded')
RING = 0x200000
LIBMPR_BASE = 0x7f5f544000          # analyze-wbi.md 三重实证
LIBMPR_END = LIBMPR_BASE + 0x16c000

def load():
    L = json.load(open(os.path.join(DEC, 'layout.json')))
    secs = sorted(L['sections'], key=lambda s: s['physical'])
    return L, secs

def find_sec(secs, p):
    for i, s in enumerate(secs):
        if s['physical'] <= p < s['physical'] + s['bytes']:
            return i, p - s['physical']
    return None, None

def scan(secs, pred, label, limit=40, need=32):
    """对每节按 8 字节对齐扫描, pred(arr, i, raw, off) → bool。"""
    hits = []
    for s in secs:
        raw = open(os.path.join(DEC, s['decoded_file']), 'rb').read()
        n = len(raw)
        for off in range(0, n - need + 1, 8):
            try:
                a = struct.unpack_from('<4Q', raw, off)
            except struct.error:
                break
            if pred(a, raw, off):
                hits.append((s, off, a))
                if len(hits) >= limit:
                    print('  ... 命中超过 %d 条, 截断' % limit)
                    return hits
    return hits

def main():
    L, secs = load()
    print('快照: %d 节, %d 字节, 源 sha256 %s' % (len(secs), L['snapshot_bytes'], L['source_sha256'][:16]))

    # ---- 1. glibc mmap chunk 头 ----
    # 修正: glibc 对 mmap 请求按页取整 (mmap chunk size = round_up_page(req + 0x10)),
    # 2MB 请求 → 映射 0x201000, size 字段 = 0x201000 | IS_MMAPPED(2) = 0x201002。
    # 旧值 0x200002/0x200012 是错的 (第一轮 0 命中是搜索值错, 不是环不在)。
    # prev_size 字段对 mmap chunk 无意义, 不约束它, 只搜 size。
    print('\n[1] mmap chunk 头 (size=0x201002, 即 2MB 环的 glibc mmap chunk)')
    h = scan(secs, lambda a, r, o: a[1] == 0x201002, 'chunk', limit=200)
    print('  命中 %d 处' % len(h))
    for s_, off, a in h[:20]:
        print('    sec %4d +0x%06x  phys 0x%09x  prev_size=0x%x' % (s_['index'], off, s_['physical'] + off, a[0]))
    # 节内放不下整个头+环的情况: 头所在节剩余字节 (环内容大概率跨节)
    for s_, off, a in h[:20]:
        print('      → 该节剩余 %d 字节 (环 2MB 需跨节)' % (s_['bytes'] - off))

    # ---- 2. RingBuffer 对象 ----
    # Init (0x144870): str x21,[x19]=base ; str w20,[x19,#8]=size(u32) ; stur xzr,[x19,#0xc]
    #   ⇒ [+0]=base 指针, [+8]=0x0000000000200000, [+0x10]=0
    # base 合理性约束 (来自 analyze-wbi.md): 真机用户态 mmap 区在 0x7f5f_xxxxxxx 一带, 且页对齐。
    # 第一轮未约束时出现的 0x1000800000000 / 0x660000 是巧合数据, 不是环。
    print('\n[2] RingBuffer 对象 ([+0]=ptr, [+8]=0x200000, [+0x10]=0), base ∈ 用户态 mmap 区')
    def rb(a, r, o):
        return a[1] == RING and a[2] == 0
    h = scan(secs, rb, 'rb', limit=100000)
    print('  结构候选共 %d 处 (不截断)' % len(h))
    def bucket(v):
        if v >> 40 in (0x7f, 0x7e): return 'mmap区 0x7f..'
        if 0x5555_0000_0000 <= v < 0x5556_0000_0000: return 'heap 0x55..'
        if 0x200_0000_0000 <= v < 0x230_0000_0000: return '物理地址样式 0x20..'
        if v < 0x1_0000: return '小整数'
        return '其他'
    import collections
    print('  base 值分布:', collections.Counter(bucket(a[0]) for _, _, a in h).most_common())
    good = [(s_, off, a) for s_, off, a in h if (a[0] >> 40) in (0x7f, 0x7e) and a[0] & 0xfff == 0]
    print('  base 落在 0x7f../0x7e.. 且页对齐: %d 处' % len(good))
    for s_, off, a in good[:30]:
        print('    sec %4d +0x%06x  phys 0x%09x  base VA=0x%x  → 环末尾 VA=0x%x' % (
            s_['index'], off, s_['physical'] + off, a[0], a[0] + RING))

    # ---- 3. 播放状态旁证: 快照里指向 libmpr 文本区 [B, B+0x16c000) 的指针数量 ----
    print('\n[3] 指向 libmpr 映像的 8 字节指针 (判断 libmpr 是否已加载/在用)')
    import numpy as np
    cnt = 0; per = {}
    for s in secs:
        raw = open(os.path.join(DEC, s['decoded_file']), 'rb').read()
        n8 = len(raw) // 8
        if n8 == 0: continue
        arr = np.frombuffer(raw, dtype='<u8', count=n8)
        m = (arr >= LIBMPR_BASE) & (arr < LIBMPR_END)
        c = int(m.sum())
        if c:
            cnt += c; per[s['index']] = c
    print('  共 %d 个, 分布在 %d 节; 前 10 节: %s' % (cnt, len(per), sorted(per.items(), key=lambda kv: -kv[1])[:10]))

    # ---- 4. mdat/MP4 特征 (ftyp) 在快照中的出现: 旁证是否在回放视频 ----
    print('\n[4] MP4 "ftyp" box 出现次数 (旁证是否有 MP4 文件映射)')
    n = 0; where = []
    for s in secs:
        raw = open(os.path.join(DEC, s['decoded_file']), 'rb').read()
        c = raw.count(b'ftyp')
        if c:
            n += c; where.append((s['index'], c, s['bytes']))
    print('  %d 处, 所在节 (idx, count, bytes): %s' % (n, where[:15]))

if __name__ == '__main__':
    main()
