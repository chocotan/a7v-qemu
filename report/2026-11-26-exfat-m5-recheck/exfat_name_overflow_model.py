#!/usr/bin/env python3
"""PFENT_EXFAT_LoadFileNameFromBuf (M5 libInfraFsys.so 0x977fc) 写入语义模型, 与反汇编逐条对应。

反汇编:
  977fc: stp x29,x30,[sp,#-0x20]!
  9780c: mov w19, #0
  97810: ldrh w0, [x20, w19, sxtw #1]      ; a0[v1] (v1 带符号字扩展, 不回绕)
  97814: cbnz w0, 9783c                    ; 非 NUL → 继续
  97818: add x0, x20, w19, uxtb #1         ; dst = a0 + (u8)v1          ★ 无符号字节扩展
  9781c: add w19, w19, #0xf                ; v1 += 15
  97820: add x1, x1, #2                    ; src = entry + 2
  97824: mov x2, #0x1e                     ; 30 字节
  97828: bl  pf_memcpy
  9782c: strh wzr, [x20, w19, sxtw #1]     ; a0[v1+15] = 0             ★ 带符号扩展, 不回绕
  9783c: add w19, w19, #1 ; and w19, w19, #0xff ; b 97810   ; v1 = (v1+1) & 0xff   ★ 8 位回绕

要点:
  A. 写入起点 = 缓冲里第一个 NUL 的位置 (不是线性尾部). 名称里埋 NUL 可把后续条目重定向到任意位置.
  B. memcpy 起点用 uxtb (0..255), 但 NUL 终止符用 sxtw (v1+15 可到 270) → 终止符比 memcpy 多走.
  C. 18 条时, 第 18 条起点 255, memcpy 覆盖 short[255..269] = PFENT +0x1FE..+0x21C, NUL 在 short[270] = +0x21C.
"""
def load_name(buf, entry, trace=None):
    """buf: list[short] (len ≥ 272), entry: 32 字节 bytes. 返回 buf."""
    v1 = 0
    while True:
        if buf[v1] != 0:
            v1 = (v1 + 1) & 0xff
            continue
        break
    dst = v1 & 0xff                      # uxtb
    for k in range(15):
        buf[dst + k] = entry[2 + 2 * k] | (entry[3 + 2 * k] << 8)
    v1 = (v1 + 15)
    buf[v1] = 0                          # sxtw: 不回绕
    if trace is not None:
        trace.append((dst, dst + 14, v1))
    return buf

def name_entry(chars15):
    e = bytearray(32); e[0] = 0xC1; e[1] = 0
    for k, c in enumerate(chars15):
        e[2 + 2 * k] = c & 0xff; e[3 + 2 * k] = (c >> 8) & 0xff
    return bytes(e)

if __name__ == '__main__':
    PFENT_NAME = 0  # 名称在 PFENT+0
    print('PFENT 布局: 名称 short[0..255] @ +0x000..+0x1FF ; +0x200 校验和区 ; +0x208 flags ; +0x210 DataLength(u64) ; +0x21c 时间戳(u16)')
    print()
    # ---- 场景 1: 线性 18 条, 无 NUL 埋点 ----
    buf = [0] * 300; tr = []
    for i in range(18):
        load_name(buf, name_entry([0x0041 + i] * 15), tr)
    print('[1] 线性 18 条 (每条 15 个相同字符):')
    for i, (a, b, nul) in enumerate(tr[15:], start=16):
        print('    条目 %2d: memcpy short[%3d..%3d] = PFENT+%#05x..+%#05x ; NUL @ short[%d] = PFENT+%#05x' % (
            i, a, b, 2 * a, 2 * b + 1, nul, 2 * nul))
    oob = [i for i in range(256, 272) if buf[i] != 0]
    print('    越界写入的 short 下标:', oof if (oof := oob) else '(无)', ' → PFENT+%#x..+%#x' % (2 * min(oob), 2 * max(oob) + 1))
    print('    +0x210 (short[264..267]) =', ' '.join('%04x' % buf[i] for i in range(264, 268)), ' ← 条目 18 的字符 9..12, 攻击者可控')
    print('    +0x208 (short[260..263]) =', ' '.join('%04x' % buf[i] for i in range(260, 264)), ' ← 条目 18 的字符 5..8, 攻击者可控')
    print()
    # ---- 场景 2: 埋 NUL 定向写 +0x210, 不碰 flags ----
    # 目标: 只改 short[264..267], 不动 short[260..263]. 需要让某条从 264 开始写.
    # 条目 17 写到 240..254, NUL 在 255. 第 18 条若从 255 开始, 写 255..269 会碰 260..263.
    # 用 17 条正常 + 第 18 条内部埋 NUL: 第 18 条从 255 写 15 字符 (255..269), 其中 short 255..259 放 NUL? 不行, NUL 会终止后续.
    # 换法: 先用一条把 NUL 放到 264: 第 18 条从 255 写 [x,x,x,x,x,NUL,...]: memcpy 仍写满 15 字符 (255..269), NUL 在 270.
    #   → 第 18 条 memcpy 本身就覆盖 264..267. flags 260..263 也被同一条覆盖, 但攻击者可在条目里把 260..263 设为原 flags 值 (需知道原值).
    print('[2] 定向写的边界:')
    print('    memcpy 固定写 15 short, 起点由缓冲内第一个 NUL 决定. 条目 N 起点范围 0..255 (uxtb).')
    print('    → 可以让某条从 260 或 264 开始写, 但单条总跨 30 字节, 无法只碰 +0x210 而完全不碰 +0x208.')
    print('    → 实际做法: 第 18 条从 255 起, 一次写 255..269; 在条目里把 260..263 填成 flags 的合法值 (DoFindEntry 在 0x995a8 只测 bit4).')
    print()
    # ---- 场景 3: v1 的 8 位回绕 (只推导, 不执行: 全非零缓冲会让 0x97810..0x97844 死循环) ----
    print('[3] 缓冲 0..255 全非零时再调一次 (未执行, 仅推导):')
    print('    v1: 0→255 全非零, (255+1)&0xff = 0 回到起点仍非零 → 0x97810..0x97844 无限循环 (CPU 100%, 等看门狗复位).')
    print('    正常条目集每条都在 v1+15 写 NUL, 缓冲不会全非零; 该场景只是理论边界, 不构成可用原语.')
    print()
    # ---- 断言: 与反汇编一致 ----
    buf = [0] * 300
    for i in range(18): load_name(buf, name_entry([0x0100 + i] * 15))
    assert buf[255] == 0x0111 and buf[269] == 0x0111, '第 18 条应写 255..269'
    assert buf[270] == 0 and buf[271] == 0, 'NUL 在 270, 271 未动'
    assert buf[264:268] == [0x0111] * 4, '+0x210 = short[264..267] 属第 18 条'
    print('OK: 模型与 0x97810..0x97844 一致')
