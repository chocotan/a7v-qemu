#!/usr/bin/env python3
"""Build only local guest input artifacts, linked to supplied M5 glibc 2.31."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'source/input'
OUT = ROOT / 'runtime/research/input-build'
GUEST = ROOT / 'runtime/prepared/root'
EXPECTED = {
    'usr/lib/appFw.so': '23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472',
    'usr/lib/libObj.so': '80fd8491ade7d51ee1baa83cfc78f608c53b94c39d22ae316b7c6a1c1c412768',
    'usr/lib/libosal_uipc.so': 'a50fbb0540ba093f2df266289aa13a3caec77323887e24eb74f634c42880977d',
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for relative, expected in EXPECTED.items():
        assert digest(GUEST / relative) == expected, relative
    windows = json.loads((OUT / 'windows.json').read_text())
    with (GUEST / 'usr/lib/libosal_uipc.so').open('rb') as stream:
        elf = ELFFile(stream)
        segments = [s for s in elf.iter_segments() if s['p_type'] == 'PT_LOAD']
        for row in windows:
            assert row['sha256'] == EXPECTED[row['path']]
            va, size = int(row['va'],16), row['size']
            seg = next(s for s in segments if s['p_vaddr'] <= va and va+size <= s['p_vaddr']+s['p_filesz'])
            offset = seg['p_offset']+va-seg['p_vaddr']
            assert offset == int(row['file_offset'],16)
            stream.seek(offset)
            raw = stream.read(size)
            assert raw.hex() == row['raw_hex'] and hashlib.sha256(raw).hexdigest() == row['raw_sha256']
        symbols = elf.get_section_by_name('.dynsym')
        records = []
        for r in elf.get_section_by_name('.rela.dyn').iter_relocations():
            if r['r_offset'] == 0x1bd90:
                symbol = symbols.get_symbol(r['r_info_sym'])
                assert r['r_info_type'] == 257 and symbol.name == 'u_osal_init'
                assert symbol['st_value'] == 0x2898
                records.append({'va':'0x1bd90','type':257,'symbol':symbol.name,'symbol_va':'0x2898'})
        assert len(records) == 1
    native_contract = {
        'sha256': EXPECTED['usr/lib/libosal_uipc.so'], 'init_array': records,
        'constructor_chain': ['u_osal_init@0x2898','u_uipc_init@0x3758','do_init@0x3440'],
        'constructor_note': 'real atfork registration plus do_init; not pthread_once; u_osal_init ignores do_init return',
        'sender': {'allocate':'int(uint32_t,void **,uint32_t,int32_t)',
                   'set_source':'void(void *,uint32_t)', 'send_free':'int(uint32_t,void *)'},
        'observer': {'receive':'int(uint32_t,void **,int32_t)',
                     'timeout_pins':['0x69e0 add w0,w2,#1','0x69ec mov w23,w2','0x3e10 str w2,[sp,#0x40]'],
                     'size':'uint32_t(void *), msg-8 @0x855c',
                     'source':'uint32_t(void *), msg-12 @0x8578'},
        'native_windows_verified':len(windows), 'guest_execution_verified':False,
    }
    (OUT/'native-abi.json').write_text(json.dumps(native_contract,indent=2)+'\n')
    libc = GUEST / 'lib/aarch64-linux-gnu'
    libraries = [libc / p for p in ('libc-2.31.so','libdl-2.31.so','ld-2.31.so')]
    common = ['clang','--target=aarch64-linux-gnu','-std=c11','-fuse-ld=lld','-nostdlib',
              '-O2','-mno-outline-atomics','-Wall','-Wextra','-Werror',
              '-isystem','/usr/aarch64-linux-gnu/include','-I'+str(SRC)]
    targets = {
        'a7m5-key': ['-fPIE','-pie',str(SRC/'key.c'),str(SRC/'sender.c'),
                     '-Wl,-e,_start','-Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1'],
        'libm5-key-observe.so': ['-shared','-fPIC','-fvisibility=hidden',str(SRC/'observe.c')],
    }
    result = {'passed':False,'original_native_inputs':EXPECTED,
              'glibc_inputs':{str(p.relative_to(GUEST)):digest(p) for p in libraries+[libc/'libpthread-2.31.so']},
              'commands':[], 'artifacts':{},'vm_started':False,'input_verified':False}
    env = {**os.environ,'LC_ALL':'C'}
    result['tool_versions'] = {tool: subprocess.run([tool,'--version'],text=True,
        capture_output=True,check=True,env=env).stdout.splitlines()[0]
        for tool in ('clang','ld.lld','readelf')}
    for name, extra in targets.items():
        command = common + extra + [str(p) for p in libraries] + ['-Wl,--no-undefined','-o',str(OUT/name)]
        run = subprocess.run(command,text=True,capture_output=True,env=env)
        result['commands'].append({'command':command,'rc':run.returncode,'stdout':run.stdout,'stderr':run.stderr})
        (OUT/'build.json').write_text(json.dumps(result,indent=2)+'\n')
        run.check_returncode()
        info = subprocess.run(['readelf','-hW','-lW','-dW','-VW','--dyn-syms',str(OUT/name)],
                              text=True,capture_output=True,check=True,env=env).stdout
        (OUT/(name+'.elf.txt')).write_text(info)
        versions = sorted(set(re.findall(r'GLIBC_([0-9]+\.[0-9]+(?:\.[0-9]+)?)',info)))
        assert all(tuple(map(int,v.split('.'))) <= (2,31) for v in versions), versions
        assert 'GLIBC_PRIVATE' not in info
        with (OUT/name).open('rb') as stream:
            elf = ELFFile(stream)
            assert elf['e_machine'] == 'EM_AARCH64' and elf.elfclass == 64
            defined = [s.name for s in elf.get_section_by_name('.dynsym').iter_symbols()
                       if s['st_shndx'] != 'SHN_UNDEF' and s['st_info']['bind']=='STB_GLOBAL'
                       and s['st_other']['visibility']=='STV_DEFAULT' and s.name]
            if name.endswith('.so'): assert defined == ['osal_rcv_msg_tmo'], defined
        result['artifacts'][name] = {'sha256':digest(OUT/name),'glibc_versions':versions,
            'needed':re.findall(r'Shared library: \[([^\]]+)\]',info),'defined_exports':defined}
    history = ROOT/'runtime/research/input'
    result['historical_provenance'] = {str(p.relative_to(ROOT)):digest(p) for p in [
        history/'m5_input_abi.h',history/'status-final/virtual_button_packet.h',
        history/'status-final/REPORT.md',history/'status-final/windows.json',history/'status-final/verification.json',
        ROOT/'source/bootstrap/thread-inspect.c']}
    result['source_sha256'] = {str(p.relative_to(ROOT)):digest(p) for folder in (SRC,ROOT/'tests/input')
                             for p in sorted(folder.iterdir()) if p.is_file()}
    result['native_evidence_sha256'] = {str(p.relative_to(OUT)):digest(p) for p in sorted(OUT.glob('*.json'))
                                      if p.name not in ('build.json','host-tests.json')}
    result['passed']=True
    (OUT/'build.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result['artifacts'],indent=2))


if __name__ == '__main__':
    main()
