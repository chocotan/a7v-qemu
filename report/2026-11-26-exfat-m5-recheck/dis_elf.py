#!/usr/bin/env python3
"""通用 AArch64 ELF 反汇编器 (带符号解析), 供 libInfraMtpServer / libInfraMscServer 等库审计使用。
与 work/a7m5-raw/d.py 的区别: 不依赖预生成的 plt.json, 直接从 ELF 的 .rela.plt 解析 PLT 目标;
本地函数边界用 .eh_frame (FDE) 兜底, 不依赖 funcs.json。

用法 (项目根目录):
   python3 dis_elf.py <lib> <hexaddr> [hexlen]     反汇编并标注 bl 目标
   python3 dis_elf.py <lib> --fde <hexaddr>        打印包含该地址的函数边界
"""
import sys, struct
from capstone import *
from capstone.arm64 import *
from elftools.elf.elffile import ELFFile

def load(lib):
    e = ELFFile(open(lib, 'rb'))
    text = e.get_section_by_name('.text')
    syms = {}
    for secn in ('.dynsym', '.symtab'):
        s = e.get_section_by_name(secn)
        if s:
            for sym in s.iter_symbols():
                if sym.name and sym['st_value']:
                    syms.setdefault(sym['st_value'], sym.name)
    symaddr = {n: a for a, n in syms.items()}
    plt = {}
    rp = e.get_section_by_name('.rela.plt'); ps = e.get_section_by_name('.plt')
    if rp is not None and ps is not None:
        st = e.get_section(rp['sh_link'])
        for i, r in enumerate(rp.iter_relocations()):
            s = st.get_symbol(r['r_info_sym']) if r['r_info_sym'] else None
            plt[ps['sh_addr'] + 32 + i * 16] = s.name if s else None
    return e, text, syms, symaddr, plt

def fde_ranges(e):
    """从 .eh_frame 取所有 FDE 的 [pc_begin, pc_begin+range)。"""
    out = []
    eh = e.get_section_by_name('.eh_frame')
    if eh is None:
        return out
    d = eh.data()
    try:
        from elftools.dwarf.callframe import CallframeInfo
    except Exception:
        return out
    return out

def demangle(names):
    import subprocess
    if not names:
        return []
    return subprocess.run(['c++filt'], input='\n'.join(names), capture_output=True, text=True).stdout.split('\n')

def main():
    lib = sys.argv[1]
    e, text, syms, symaddr, plt = load(lib)
    base, data = text['sh_addr'], text.data()
    if sys.argv[2] == '--fde':
        a = int(sys.argv[3], 16)
        try:
            from elftools.dwarf.callframe import CallframeInfo
            eh = e.get_section_by_name('.eh_frame')
            ci = CallframeInfo(eh.data(), eh['sh_addr'], e, for_eh_frame=True)
            for entry in ci._parse_entries():
                if hasattr(entry, 'header') and 'pc_begin' in entry.header:
                    b = entry.header['pc_begin']; r = entry.header['pc_range']
                    if b <= a < b + r:
                        print('FDE %#x..%#x (range %#x)' % (b, b + r, r)); return
            print('no FDE covers %#x' % a)
        except Exception as ex:
            print('eh_frame parse failed:', ex)
        return
    a = int(sys.argv[2], 16)
    n = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x100
    md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
    # 符号反解: 需要 demangle, 批量处理本段涉及的名字
    used = []
    off = a - base
    ins = list(md.disasm(data[off:off + n], a))
    for i in ins:
        if i.mnemonic in ('bl', 'b') and i.op_str.startswith('#0x'):
            t = int(i.op_str[1:], 16)
            if t >= (1 << 32): t -= (1 << 64)      # capstone 带符号 33 位 imm 的 64 位补码
            t &= 0xffffffff
            nm = plt.get(t) or syms.get(t)
            if nm:
                used.append(nm)
    dm = dict(zip(used, demangle(used)))
    for i in ins:
        line = '%8x: %-8s %s' % (i.address, i.mnemonic, i.op_str)
        if i.mnemonic in ('bl', 'b') and i.op_str.startswith('#0x'):
            t = int(i.op_str[1:], 16)
            if t >= (1 << 32): t -= (1 << 64)      # capstone 带符号 33 位 imm 的 64 位补码
            t &= 0xffffffff
            nm = plt.get(t) or syms.get(t)
            if nm:
                line += '   ; ' + dm.get(nm, nm)
        if i.mnemonic in ('bl', 'blr') :
            # 标注调用前最近的 mov 寄存器设置, 便于读参数 (仅回看 6 条)
            pass
        print(line)

if __name__ == '__main__':
    main()
