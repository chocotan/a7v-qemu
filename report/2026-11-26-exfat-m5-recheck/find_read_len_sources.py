#!/usr/bin/env python3
"""在 libmpr.so 里找 Fsys_Read / Fsys_ReadFile 调用点, 回看其长度参数 (w2 / x2) 的来源,
并标注该函数是否在长度来源之前调用过 Fsys_Stat / GetFileSize。
目的: 找"按 st_size 分配、按另一长度读"或"读长度直接 = st_size 但缓冲另有来源"的模式。
用法 (项目根): python3 find_read_len_sources.py"""
import re, bisect, subprocess
from capstone import *; from capstone.arm64 import *
from elftools.elf.elffile import ELFFile
L = 'final/a7m5-qemu/runtime/original-usr/lib/libmpr.so'
e = ELFFile(open(L, 'rb')); t = e.get_section_by_name('.text'); base, data = t['sh_addr'], t.data()
syms = {}; fsz = {}; plt = {}; pltname = {}
for s in e.iter_sections():
    if s.name == '.dynsym':
        for sym in s.iter_symbols():
            if sym.name and sym['st_value']:
                syms.setdefault(sym['st_value'], sym.name)
                if sym['st_size']: fsz[sym['st_value']] = sym['st_size']
        break
rp = e.get_section_by_name('.rela.plt'); ps = e.get_section_by_name('.plt'); st = e.get_section(rp['sh_link'])
for i, r in enumerate(rp.iter_relocations()):
    s = st.get_symbol(r['r_info_sym']) if r['r_info_sym'] else None
    a = ps['sh_addr'] + 32 + i * 16; plt[a] = s.name if s else None
    if s: pltname.setdefault(s.name, a)
READS = ['Fsys_Read', 'Fsys_ReadFile', 'Fsys_ReadAsync']
STATS = {'Fsys_Stat', '_ZN3mpr11GetFileSizeEPKcRm'}
md = Cs(CS_ARCH_ARM64, CS_MODE_ARM); md.detail = True
ins = list(md.disasm(data, base))
fs = sorted(syms)
def owner(a):
    i = bisect.bisect_right(fs, a) - 1
    return syms[fs[i]] if i >= 0 else '?'
read_t = {a for n in READS for a in [pltname.get(n)] if a}
stat_t = {a for n in STATS for a in [pltname.get(n)] if a}
names = set(); rows = []
for i, x in enumerate(ins):
    if x.mnemonic != 'bl' or not x.op_str.startswith('#0x'): continue
    imm = int(x.op_str[1:], 16); imm &= 0xffffffff
    if imm not in read_t: continue
    fn = owner(x.address); names.add(fn)
    # 回看最多 30 条找 w2/x2 的赋值
    len_src = '?'; ev = ''
    for p in reversed(ins[max(0, i - 30):i]):
        ops = p.op_str.replace(' ', '').split(',')
        if p.mnemonic in ('mov', 'movz', 'ldr', 'ldp', 'add', 'sub', 'lsl', 'sxtw', 'uxtw', 'and', 'orr', 'ldur', 'ldrsw', 'cmp') and ops[0] in ('w2', 'x2'):
            len_src = '%s %s' % (p.mnemonic, p.op_str); ev = '%#x' % p.address
            if p.mnemonic in ('ldr', 'ldur', 'ldp') and 'sp' in p.op_str:
                len_src += '  (来自栈变量)'
            break
    # 该函数是否调过 stat
    lo = int([k for k in fs if k <= x.address][-1]) if fs else 0
    hi = lo + fsz.get(lo, 0)
    has_stat = any(lo <= y.address < hi and y.mnemonic == 'bl' and y.op_str.startswith('#0x') and (int(y.op_str[1:], 16) & 0xffffffff) in stat_t for y in ins if abs(y.address - x.address) < 0x4000)
    rows.append((x.address, fn, plt.get(imm), len_src, ev, has_stat))
dm = dict(zip(sorted(names), subprocess.run(['c++filt'], input='\n'.join(sorted(names)), capture_output=True, text=True).stdout.split('\n')))
print('Fsys_Read* 调用点 %d 处' % len(rows))
for a, fn, rn, ls, ev, hs in rows:
    print('  %#x %-12s in %-70s len ← %-40s %s' % (a, rn, dm.get(fn, fn)[:70], ls[:40], '[同函数有 Stat]' if hs else ''))
