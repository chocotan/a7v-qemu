#!/usr/bin/env python3
"""在 libInfraFsys.so 全文中, 找所有以 'x19+off' 形式访问 PFENT 偏移 off 的指令 (x19 是 DoFindEntry 里的 PFENT),
并扩展到任意基址寄存器: 列出所有 [xN, #off] 访问, 按函数分组。
用法: python3 pfent_field_access.py <lib> <off_hex> [<off_hex> ...]"""
import sys, re, bisect, subprocess
from capstone import *
from capstone.arm64 import *
from elftools.elf.elffile import ELFFile
LIB = sys.argv[1]; OFFS = [int(a, 16) for a in sys.argv[2:]]
e = ELFFile(open(LIB, 'rb'))
text = e.get_section_by_name('.text'); base, data = text['sh_addr'], text.data()
syms = {}; fsz = {}
for s in e.iter_sections():
    if s.name == '.dynsym':
        for sym in s.iter_symbols():
            if sym.name and sym['st_value']:
                syms.setdefault(sym['st_value'], sym.name)
                if sym['st_size']: fsz[sym['st_value']] = sym['st_size']
        break
fstarts = sorted(syms)
def owner(a):
    i = bisect.bisect_right(fstarts, a) - 1
    if i >= 0:
        s = fstarts[i]
        if s in fsz and a < s + fsz[s]: return syms[s]
    return 'sub_%#x' % (fstarts[i] if i >= 0 else a)
md = Cs(CS_ARCH_ARM64, CS_MODE_ARM); md.detail = True
pat = re.compile(r'^\s*(\w+)\s+(.*)$')
rows = {o: [] for o in OFFS}
for x in md.disasm(data, base):
    m = re.search(r'\[(x\d+|sp)(?:,\s*#(-?0x[0-9a-f]+|-?\d+))?\]', x.op_str)
    if not m: continue
    off = int(m.group(2), 0) if m.group(2) else 0
    if off in rows and x.mnemonic not in ('adrp', 'cmp', 'add'):
        rows[off].append((x.address, x.mnemonic, x.op_str, m.group(1)))
for o in OFFS:
    print('== PFENT+%#x' % o)
    byfn = {}
    for a, mn, ops, reg in rows[o]:
        byfn.setdefault(owner(a), []).append((a, mn, ops, reg))
    for fn, lst in sorted(byfn.items(), key=lambda kv: -len(kv[1])):
        if not fn.startswith(('PFENT', 'PFDIR', 'PFEX', 'PFCLUSTER', 'PF', 'PrFILE', 'sub_0x9', 'sub_0x7', 'sub_0x6', 'sub_0x5')):
            continue
        reads = [r for r in lst if r[1].startswith(('ldr', 'ldrb', 'ldrh', 'ldur', 'ldp', 'tst', 'tbz', 'tbnz'))]
        writes = [r for r in lst if r[1].startswith(('str', 'stur', 'stp', 'sturb', 'strh'))]
        print('   %-44s 读 %2d 写 %2d  读点: %s' % (fn, len(reads), len(writes), ', '.join('%#x %s' % (r[0], r[2]) for r in reads[:6])))
