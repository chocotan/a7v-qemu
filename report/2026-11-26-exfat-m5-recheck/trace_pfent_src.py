#!/usr/bin/env python3
"""在 libInfraFsys.so 里, 对调用 DoFindEntry / DoGetEntryOfPath / GetEntryOfIter 的每个点,
回看最多 40 条指令, 找出传给被调函数 x1 (PFENT 指针) 的值来自哪里:
  - 'sp+imm'  → 栈上结构
  - 堆分配函数返回值 (PFCACHE_Allocate*/pf_malloc/malloc/calloc/operator new) → 堆
  - 来自本函数的某个参数 (未在本函数内分配) → 需再上一层
输出: 调用点 → x1 的来源分类 + 证据指令。"""
import sys, bisect, re
from capstone import *
from capstone.arm64 import *
from elftools.elf.elffile import ELFFile

LIB = sys.argv[1]
TARGETS = [int(a, 16) for a in sys.argv[2:]]
e = ELFFile(open(LIB, 'rb'))
text = e.get_section_by_name('.text'); base, data = text['sh_addr'], text.data()
syms = {}; fsz = {}; plt = {}
for s in e.iter_sections():
    if s.name == '.dynsym':
        for sym in s.iter_symbols():
            if sym.name and sym['st_value']:
                syms.setdefault(sym['st_value'], sym.name)
                if sym['st_size']: fsz[sym['st_value']] = sym['st_size']
        break
rp = e.get_section_by_name('.rela.plt'); ps = e.get_section_by_name('.plt')
if rp is not None and ps is not None:
    st = e.get_section(rp['sh_link'])
    for i, r in enumerate(rp.iter_relocations()):
        s = st.get_symbol(r['r_info_sym']) if r['r_info_sym'] else None
        plt[ps['sh_addr'] + 32 + i * 16] = s.name if s else None
def name(a): return plt.get(a) or syms.get(a) or ''
md = Cs(CS_ARCH_ARM64, CS_MODE_ARM); md.detail = True
ins = list(md.disasm(data, base))
fstarts = sorted(syms)
def owner(a):
    i = bisect.bisect_right(fstarts, a) - 1
    if i >= 0:
        s = fstarts[i]
        if s in fsz and a < s + fsz[s]: return syms[s]
    return 'sub_%#x' % a
ALLOC = re.compile(r'(PFCACHE_Allocate|pf_malloc|pf_calloc|\bmalloc\b|\bcalloc\b|_Znwm|_Znam|AllocDmm|pf_memalign)')
for t in TARGETS:
    tg = {t} | {p for p, n in plt.items() if n and syms.get(t) == n}
    print('== %#x %s' % (t, name(t)))
    for i, x in enumerate(ins):
        if x.mnemonic == 'bl' and x.op_str.startswith('#0x') and int(x.op_str[1:], 16) in tg:
            src = '未知(透传?)'; ev = ''
            reg = None
            for p in reversed(ins[max(0, i - 40):i]):
                ops = p.op_str.replace(' ', '').split(',')
                if p.mnemonic in ('mov', 'add') and ops[0] == 'x1' and reg is None:
                    if len(ops) == 2 and ops[1] == 'sp':
                        src = '栈 sp+0'; ev = '%#x %s %s' % (p.address, p.mnemonic, p.op_str); break
                    if len(ops) == 3 and ops[1] == 'sp' and ops[2].startswith('#'):
                        src = '栈 sp+%s' % ops[2][1:]; ev = '%#x %s %s' % (p.address, p.mnemonic, p.op_str); break
                    if len(ops) == 2 and re.match(r'^x\d+$', ops[1]):
                        reg = ops[1]; ev = '%#x %s %s' % (p.address, p.mnemonic, p.op_str)
                        # 继续回看该寄存器的来源
                        continue
                    if len(ops) == 3 and re.match(r'^x\d+$', ops[1]) and ops[2] == 'sp':
                        src = '栈 %s = sp' % reg; break
                if reg and p.mnemonic == 'bl' and p.op_str.startswith('#0x'):
                    n = name(int(p.op_str[1:], 16))
                    if ALLOC.search(n):
                        src = '堆 (%s 返回值 → %s)' % (n, reg)
                        ev += ' | %#x bl %s' % (p.address, n)
                    break
                if reg and p.mnemonic in ('ldr', 'ldp') and ('sp' in p.op_str):
                    src = '来自栈变量 (%s)' % reg; ev += ' | %#x %s %s' % (p.address, p.mnemonic, p.op_str); break
                if reg and p.mnemonic in ('ldr',) and ('x' in p.op_str.split(',')[1] if ',' in p.op_str else ''):
                    src = '来自某结构字段 (%s)' % reg; ev += ' | %#x %s %s' % (p.address, p.mnemonic, p.op_str); break
            print('   %#x in %-44s  x1 ← %s   [%s]' % (x.address, owner(x.address), src, ev))
