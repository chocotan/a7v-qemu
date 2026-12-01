#!/usr/bin/env python3
"""在 libmpr.so 中定位 MP4 box tag 常量 (stsz/stco/stsc/...) 的真实出现形式:
   (a) 指令立即数 movz+movk 组合  (b) .rodata/.data 里的 u32 常量 (BE 或 LE 存放)  (c) 字面量 ldlit 池。
目的是找到真正的 stsz 解析器 (此前报告把它误标为 0x2a2970, 实为 libWav 函数)。"""
import struct, sys
from capstone import *
from capstone.arm64 import *
from elftools.elf.elffile import ELFFile

LIB = sys.argv[1] if len(sys.argv) > 1 else 'final/a7m5-qemu/runtime/original-usr/lib/libmpr.so'
TAGS = {b'stsz': 'stsz', b'stz2': 'stz2', b'stco': 'stco', b'co64': 'co64', b'stsc': 'stsc',
        b'stts': 'stts', b'stss': 'stss', b'stsd': 'stsd', b'stbl': 'stbl', b'ctts': 'ctts'}
e = ELFFile(open(LIB, 'rb'))
t = [s for s in e.iter_sections() if s.name == '.text'][0]
base, data = t['sh_addr'], t.data()
md = Cs(CS_ARCH_ARM64, CS_MODE_ARM); md.detail = True
ins = list(md.disasm(data, base))
regname = md.reg_name

def tag_of(v):
    v &= 0xffffffff
    for tg, n in TAGS.items():
        if struct.unpack('>I', tg)[0] == v:
            return n
    return None

# (a) movz lo + movk hi (同一寄存器, 4 条以内)
last = {}
found = set()
for x in ins:
    if x.mnemonic == 'movz' and len(x.operands) == 2 and x.operands[1].type == ARM64_OP_IMM:
        n = tag_of(x.operands[1].imm)
        if n: found.add((x.address, 'movz32', n, x.op_str))
        last[regname(x.operands[0].reg)] = (x.address, x.operands[1].imm)
    elif x.mnemonic == 'movk' and len(x.operands) == 2 and x.operands[1].type == ARM64_OP_IMM and 'lsl #16' in x.op_str:
        r = regname(x.operands[0].reg)
        if r in last and x.address - last[r][0] <= 16:
            n = tag_of(last[r][1] | (x.operands[1].imm << 16))
            if n: found.add((last[r][0], 'movz+movk', n, '%s | %s' % (last[r], x.op_str)))
for a in sorted(found): print('(a) %#x %s %s  %s' % a)

# (b)/(c) 数据段里的 u32 常量
for s in e.iter_sections():
    if s.name not in ('.rodata', '.data', '.data.rel.ro', '.rodata.cst8', '.rodata.cst16', '.lit8'):
        continue
    d = s.data()
    for tg, n in TAGS.items():
        be, le = tg, tg[::-1]
        for form, lbl in ((be, 'BE'), (le, 'LE')):
            i = d.find(form)
            while i != -1:
                print('(b) %s %s %s @ %#x  ctx=%r' % (s.name, n, lbl, s['sh_addr'] + i, d[max(0, i - 4):i + 8]))
                i = d.find(form, i + 1)
