#!/usr/bin/env python3
"""libptp.so 交叉引用 (直接 b/bl + PLT)。用法 (项目根):
   python3 xref_elf.py <lib> 0xADDR [0xADDR ...]
   TARGETS=glob  python3 xref_elf.py <lib> 0xADDR   → 额外列出所有以 'glob' 开头的符号被谁调用"""
import sys, struct, bisect, os
from capstone import *
from capstone.arm64 import *
from elftools.elf.elffile import ELFFile

lib = sys.argv[1]
e = ELFFile(open(lib, 'rb'))
text = e.get_section_by_name('.text'); base, data = text['sh_addr'], text.data()
syms = {}; fsz = {}
for s in e.iter_sections():
    if s.name == '.dynsym':
        for sym in s.iter_symbols():
            if sym.name and sym['st_value']:
                syms.setdefault(sym['st_value'], sym.name)
                if sym['st_size']: fsz[sym['st_value']] = sym['st_size']
        break
symaddr = {n: a for a, n in syms.items()}
plt = {}
rp = e.get_section_by_name('.rela.plt'); ps = e.get_section_by_name('.plt')
if rp is not None and ps is not None:
    st = e.get_section(rp['sh_link'])
    for i, r in enumerate(rp.iter_relocations()):
        s = st.get_symbol(r['r_info_sym']) if r['r_info_sym'] else None
        plt[ps['sh_addr'] + 32 + i * 16] = s.name if s else None
md = Cs(CS_ARCH_ARM64, CS_MODE_ARM); md.detail = True
calls = []
for x in md.disasm(data, base):
    if x.mnemonic in ('bl', 'b') and x.operands and x.operands[0].type == ARM64_OP_IMM:
        calls.append((x.address, x.operands[0].imm, x.mnemonic))
fstarts = sorted(syms)
def owner(a):
    i = bisect.bisect_right(fstarts, a) - 1
    if i >= 0:
        s = fstarts[i]
        if s in fsz and a < s + fsz[s]:
            return '%s+ %#x' % (syms[s], a - s)
    # 未导出函数: 用最近的 "stp x29,x30,[sp,#-N]!" 序言兜底
    return 'sub_%#x+ ?' % a
import subprocess
def dm(names):
    return dict(zip(names, subprocess.run(['c++filt'], input='\n'.join(names), capture_output=True, text=True).stdout.split('\n'))) if names else {}
def show(t):
    tg = {t}
    for p, n in plt.items():
        if n and symaddr.get(n) == t: tg.add(p)
    hits = [(a, m, imm) for a, imm, m in calls if imm in tg and a != t]
    print('%#x %s  (%d 处)' % (t, syms.get(t, '?'), len(hits)))
    D = dm([syms.get(t, '')] + [owner(a).split('+')[0] for a, _, _ in hits])
    for a, m, imm in hits:
        print('   %#x (%s) in %s%s' % (a, m, D.get(owner(a).split('+')[0], owner(a)), '  [PLT]' if imm != t else ''))
for a in sys.argv[2:]:
    if a.startswith('--targets='):
        pref = a.split('=', 1)[1]
        for t, n in sorted(syms.items()):
            if n.startswith(pref): show(t)
    else:
        show(int(a, 16))
