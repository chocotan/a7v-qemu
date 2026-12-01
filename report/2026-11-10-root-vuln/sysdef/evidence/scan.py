#!/usr/bin/env python3
"""AArch64 定向漏洞模式扫描（capstone）。

模式（均为"长度/计数来自外部 → 固定缓冲写"的典型形态）：
  P1  mul 之后 12 条指令内出现 memcpy/memmove/strncpy/strcpy/str 族写
  P2  调用 memcpy/memmove/strncpy/strcpy/__memcpy_chk/__sprintf_chk 等（长度可能来自参数）
  P3  sub sp, sp, <寄存器>   —— 变长 alloca
  P4  ldrh/ldrb 取 count 后 8 条内出现 strh/strb 到 [xN, xM, lsl #1]（u16 计数驱动固定数组写）

用法: scan.py <binary> [start end]     start/end 为十六进制 VMA
输出: 每条命中给出地址 + 指令 + 反汇编，便于人工按原指令复核。
"""
import re
import subprocess
import sys

from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM

# .text 等段用 objdump 取，保持与人工核对同一来源
MEMCPY_NAMES = ('memcpy', 'memmove', 'strncpy', 'strcpy', 'strcat', 'sprintf',
                '__memcpy_chk', '__strcpy_chk', '__sprintf_chk', 'snprintf',
                'vsnprintf', '__vsnprintf_chk', 'strncpy_from_user',
                'memcpy_from_user', 'copy_from_user')


def load(binary, start=None, end=None):
    """返回 [(addr, bytes)]，每段可执行区都取出来。"""
    out = subprocess.run(['aarch64-linux-gnu-objdump', '-h', binary],
                         capture_output=True, text=True).stdout
    region = []
    for line in out.splitlines():
        p = line.split()
        if len(p) < 7:
            continue
        # Idx Name Size VMA LMA FileOff Algn
        if not re.fullmatch(r'[0-9a-f]+', p[2]):
            continue
        name, size, vma, off = p[1], int(p[2], 16), int(p[3], 16), p[5]
        if not name.startswith('.'):
            continue
        with open(binary, 'rb') as f:
            f.seek(int(off, 16))
            data = f.read(size)
        region.append((vma, data, name))
    return region


def main():
    binary = sys.argv[1]
    start = int(sys.argv[2], 16) if len(sys.argv) > 2 else None
    end = int(sys.argv[3], 16) if len(sys.argv) > 3 else None
    md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
    md.detail = True
    hits = []
    total = 0
    for vma, data, name in load(binary, start, end):
        insns = list(md.disasm(data, vma))
        if start is not None:                       # 按指令地址过滤，而不是按段 VMA
            insns = [x for x in insns if start <= x.address < end]
        total += len(insns)
        for i, ins in enumerate(insns):
            m = ins.mnemonic
            # ---- P1: mul/mmaddl 后 12 条内的内存写
            if m in ('mul', 'madd', 'umaddl', 'smaddl', 'umull', 'smull'):
                win = insns[i + 1:i + 13]
                if any(w.mnemonic == 'bl' and any(n in str(w.operands[-1]) for n in MEMCPY_NAMES)
                       for w in win) or any(w.mnemonic in ('stp', 'str', 'strh', 'strb')
                                            for w in win):
                    hits.append(('P1 mul->写', ins, win[:6]))
            # ---- P2: 危险复制函数调用
            if m == 'bl':
                tgt = ins.op_str
                if any(n in tgt for n in MEMCPY_NAMES):
                    hits.append(('P2 复制调用', ins, []))
            # ---- P3: 变长栈分配
            if m == 'sub' and ins.op_str.startswith('sp, sp, x'):
                hits.append(('P3 alloca', ins, []))
            # ---- P4: u16/u8 count 驱动固定数组写
            if m in ('ldrh', 'ldrb', 'ldr'):
                win = insns[i + 1:i + 9]
                for w in win:
                    if w.mnemonic in ('strh', 'strb') and ', lsl' in w.op_str:
                        hits.append(('P4 count->定长写', ins, win))
                        break
    print(f'# {binary}  扫描指令数={total}  命中={len(hits)}')
    for kind, ins, ctx in hits:
        print(f'\n[{kind}] {ins.address:#x}: {ins.mnemonic} {ins.op_str}')
        for c in ctx:
            print(f'    {c.address:#x}: {c.mnemonic} {c.op_str}')


if __name__ == '__main__':
    main()
