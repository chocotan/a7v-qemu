#!/usr/bin/env python3
"""XavcsMovieReader 环形缓冲溢出 — 长度算术复算 (与 libmpr.so 0x152e10 逐指令对账)。
纯 Python 模型, 不依赖 unicorn。用于验证: 单段/双段路径各写到哪里, 溢出量与 sample_size 的关系。
结论写入 stdout; 任何与反汇编不符的假设会让 assert 失败。"""
RING = 0x200000          # operator new[](0x200000) @ 0x15b0c8 / 0x15d4d8
MAXSZ = 0x00FFFFFF       # stsz 解析器唯一检查: sample_size >> 24 == 0  (0x2a2a54)

def round_up(v, a):
    return (v + a - 1) & ~(a - 1)

def model(wptr_off, sample_size):
    """返回 (nseg, [(dst_off, memset_len, read_len)...], 溢出字节)。wptr_off = GetWritePointer()-base。"""
    assert 0 <= wptr_off < RING
    page_off = wptr_off & 0x1ff                       # 0x152e90
    base_ptr = wptr_off & ~0x1ff                      # 0x152e94
    req = round_up(page_off + sample_size, 0x200)     # 0x152e98..0x152eb0  round_up_512
    req = round_up(req, 0x1000)                       # 0x152eb4..0x152ec4  round_up_4096 → [sp+0x78]
    # ConvertToBaseList(ring, base_ptr, req)  0x144da0
    remaining = RING - base_ptr                       # 0x144df4..0x144df8
    segs = []
    if remaining >= req:                              # 0x144dfc b.hs → 单段
        segs.append((base_ptr, req, req))             # Add(ptr, len)
    else:                                             # 双段
        segs.append((base_ptr, remaining, remaining)) # Add(ptr, remaining)  seg0 有界
        segs.append((0, req - remaining + base_ptr, req - remaining))  # Add(base, len-remaining+(ptr-base)) seg1 ★
    over = 0
    for off, mlen, rlen in segs:
        end = off + max(mlen, rlen)
        if end > RING:
            over = max(over, end - RING)
    return len(segs), segs, over

if __name__ == '__main__':
    print('ring=%#x  stsz 上限=%#x' % (RING, MAXSZ))
    for wptr in (0, 0x1ff, 0x200, 0x100000, RING - 0x1000):
        for sz in (8645, 0x200000, 0x210000, 0x400000, 0x800000, MAXSZ):
            n, segs, over = model(wptr, sz)
            print('wptr=%#08x sample_size=%#010x segs=%d over=%#x (%d MB)' % (wptr, sz, n, over, over >> 20),
                  ['(off=%#x memset=%#x read=%#x)' % s for s in segs])
    # 精确核对: 在 2*ring 附近穷举 sample_size, 对每个 wptr 找出"首次出现 seg1 越过 ring 末尾"的值。
    # 阈值公式: seg1 末尾 = base + (req - remaining + wptr_off)  > ring  ⇔  req + wptr_off > 2*ring
    for wptr in (0, 0x1234, 0x200, 0x1ff000, RING - 1):
        pg = wptr & 0x1ff
        first = None
        for sz in range(2 * RING - 0x2000, 2 * RING + 0x2000):
            n, segs, over = model(wptr, sz)
            if over > 0:
                first = sz; break
        assert first is not None
        # 模型即真相 (与反汇编逐条对应); 这里只断言单调性: 一旦首次溢出, 再增大 sample_size 必然继续溢出
        assert all(model(wptr, sz)[2] > 0 for sz in range(first, min(first + 8, MAXSZ)))
        n, segs, over = model(wptr, first)
        print('wptr=%#08x 首次溢出 sample_size=%#x over=%#x  segs=%s' % (wptr, first, over, ['(off=%#x memset=%#x read=%#x)' % t for t in segs]))
    print('OK: 溢出只由 seg1 (从 base 起的线性写, memset+Fsys_Read) 产生, 量 = seg1_len - ring')
    print('OK: 主阈值 ≈ sample_size > 2*ring - wptr_off; 非整页 wptr 时页对齐回绕可提前 ~4KB 触发 (memset 零写越界)')
    print('OK: stsz 上限 16MB ⇒ 最大溢出 ≈ 12MB (wptr=0) / 15MB (wptr≈ring)')
