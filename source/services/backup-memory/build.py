#!/usr/bin/env python3
"""Rebuild existing virtual Backup/indicator providers; never starts a VM."""
import hashlib
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess

from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[3]
SRC = Path(__file__).resolve().parent
OUT = ROOT / 'runtime/research/backup-memory-impl'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    spec = importlib.util.spec_from_file_location('backup_input_build', ROOT / 'source/services/virtual-input/build.py')
    helper = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helper)
    exports, receipt = helper.load_helper()
    shared = ROOT / 'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
    prepared = OUT / 'kernel-build'
    if not prepared.exists():
        shutil.copytree(shared, prepared, symlinks=True)
    guarded = receipt['prepared_inputs']
    if {name: digest(prepared / name) for name in guarded} != guarded:
        raise ValueError('Backup prepared kernel ABI changed')
    catalog, _, _ = exports.kernel_export_catalog()
    osal = helper.osal_exports()
    catalog.update(osal)
    extra = OUT / 'osal_uipc.symvers'
    extra.write_text(''.join('0x00000000\t' + name + '\tosal_uipc\tEXPORT_SYMBOL\t\n'
                             for name, row in sorted(osal.items()) if row['kind'] == 'EXPORT_SYMBOL'))
    module = OUT / 'module'
    module.mkdir(parents=True, exist_ok=True)
    sources = ['Makefile', 'core.c', 'indctr_memory.c']
    for name in sources:
        shutil.copyfile(SRC / name, module / name)
    subprocess.run(['make', '-C', str(shared.parent / 'official-source/linux-kernel'),
                    'O=' + str(prepared), 'ARCH=arm64', 'CROSS_COMPILE=aarch64-linux-gnu-',
                    'M=' + str(module), 'KBUILD_EXTRA_SYMBOLS=' + str(extra), '-j2', 'modules'], check=True)
    artifacts = {}
    for name in ['a7m5_backup_memory.ko', 'a7m5_indctr_memory.ko']:
        path = module / name
        with path.open('rb') as stream:
            elf = ELFFile(stream)
            if elf['e_machine'] != 'EM_AARCH64' or elf['e_type'] != 'ET_REL':
                raise ValueError('Backup module ELF identity')
            undefined = [s.name for s in elf.get_section_by_name('.symtab').iter_symbols()
                         if s.name and s['st_shndx'] == 'SHN_UNDEF']
            if any(n not in catalog or catalog[n]['kind'] != 'EXPORT_SYMBOL' for n in undefined):
                raise ValueError('Backup module has unsupported exports')
            if b'vermagic=5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64\0' not in elf.get_section_by_name('.modinfo').data():
                raise ValueError('Backup module vermagic changed')
        artifacts[str(path.relative_to(ROOT))] = digest(path)
    record = {'status': 'passed', 'sources': {str((SRC / n).relative_to(ROOT)): digest(SRC / n) for n in sources},
              'artifacts': artifacts, 'vm_started': False, 'factory_data': False}
    (OUT / 'build-receipt.json').write_text(json.dumps(record, indent=2) + '\n')
    print('BACKUP_MEMORY_BUILD_PASS')


if __name__ == '__main__':
    main()
