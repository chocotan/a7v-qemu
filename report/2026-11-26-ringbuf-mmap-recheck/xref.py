#!/usr/bin/env python3
"""libmpr.so (或任意 AArch64 ELF) 交叉引用工具。
把 b/bl 目标按两种方式解析: (1) 直接地址  (2) 经 PLT stub → .rela.plt → 符号 (st_value 精确相等才算命中)。
调用者所属函数: 优先 .dynsym/.symtab 导出符号, 否则用 FUNCS 环境变量指定的 funcs.json (默认 work/a7m5-raw/funcs.json)。

用法: python3 xref.py 0xADDR [0xADDR ...]
      LIB=... 覆盖目标库    FUNCS=... 覆盖本地函数表
"""
import sys, os, json, bisect
from capstone import *
from capstone.arm64 import *
from elftools.elf.elffile import ELFFile

LIB = os.environ.get('LIB', 'final/a7m5-qemu/runtime/original-usr/lib/libmpr.so')
e = ELFFile(open(LIB, 'rb'))
text = [s for s in e.iter_sections() if s.name == '.text'][0]
tbase, tdata = text['sh_addr'], text.data()

addr2sym = {}
for secn in ('.dynsym', '.symtab'):
    s = e.get_section_by_name(secn)
    if s:
        for sym in s.iter_symbols():
            if sym.name and sym['st_value']:
                addr2sym.setdefault(sym['st_value'], sym.name)
symaddr = {n: a for a, n in addr2sym.items()}

# PLT: plt0 占 32 字节, 之后每 16 字节一条目, 依序对应 .rela.plt
rela_plt = e.get_section_by_name('.rela.plt')
plt2sym = {}
if rela_plt is not None:
    symtab = e.get_section(rela_plt['sh_link'])
    plt_sec = e.get_section_by_name('.plt')
    for i, r in enumerate(rela_plt.iter_relocations()):
        sym = symtab.get_symbol(r['r_info_sym']) if r['r_info_sym'] else None
        plt2sym[plt_sec['sh_addr'] + 32 + i * 16] = sym.name if sym else None

local = []
fj = os.environ.get('FUNCS', 'work/a7m5-raw/funcs.json')
if os.path.exists(fj):
    for f in json.load(open(fj))['functions']:
        local.append((f['address'], f.get('size', 0), f['name']))
    local.sort()
_lstarts = [a for a, _, _ in local]

def owner(ad):
    c = [v for v in addr2sym if v <= ad]
    if c:
        a = max(c)
        return '%s+ %#x' % (addr2sym[a], ad - a)
    i = bisect.bisect_right(_lstarts, ad) - 1
    if i >= 0:
        a, sz, n = local[i]
        if ad < a + sz:
            return '%s+ %#x' % (n, ad - a)
    return '?'

md = Cs(CS_ARCH_ARM64, CS_MODE_ARM); md.detail = True
calls = []
for ins in md.disasm(tdata, tbase):
    if ins.mnemonic in ('bl', 'b') and ins.operands and ins.operands[0].type == ARM64_OP_IMM:
        calls.append((ins.address, ins.operands[0].imm, ins.mnemonic))

for a in sys.argv[1:]:
    t = int(a, 16)
    tgts = {t}
    for paddr, nm in plt2sym.items():
        if nm and symaddr.get(nm) == t:
            tgts.add(paddr)
    print('%s %s' % (a, addr2sym.get(t, '')))
    n = 0
    for ad, imm, m in calls:
        if imm in tgts and ad != t:
            n += 1
            print('   %#x (%s) in %s%s' % (ad, m, owner(ad), ('  [via PLT %#x]' % imm) if imm != t else ''))
    if n == 0:
        print('   (no callers)')
