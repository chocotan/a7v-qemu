#!/usr/bin/env python3
"""Build a finite TEE transport against the pinned original kernel, never starts a VM."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess

from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[3]
SRC = Path(__file__).resolve().parent
OUT = ROOT / 'runtime/research/tee-transport-impl'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'tmp').mkdir(exist_ok=True)
    env = dict(os.environ, TMPDIR=str(OUT / 'tmp'), PYTHONDONTWRITEBYTECODE='1')
    sources = {str(p.relative_to(ROOT)): digest(p) for p in SRC.iterdir() if p.is_file()}
    for label, flags in [('host', ['-O2']), ('sanitized', ['-O2', '-g', '-fsanitize=address,undefined', '-fno-pie', '-no-pie'])]:
        binary = OUT / ('policy-' + label)
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', *flags,
                        str(SRC / 'selfcheck.c'), '-o', str(binary)], env=env, check=True)
        subprocess.run([str(binary)], env=env, check=True)
    spec = importlib.util.spec_from_file_location('tee_input_build', ROOT / 'source/services/virtual-input/build.py')
    helper = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helper)
    exports, receipt = helper.load_helper()
    shared = ROOT / 'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
    prepared = OUT / 'kernel-build'
    if not prepared.exists():
        shutil.copytree(shared, prepared, symlinks=True)
    guarded = receipt['prepared_inputs']
    if {name: digest(prepared / name) for name in guarded} != guarded:
        raise ValueError('TEE prepared kernel ABI changed')
    catalog, _, _ = exports.kernel_export_catalog()
    module = OUT / 'module'
    module.mkdir(exist_ok=True)
    for name in ['Makefile', 'device.c', 'policy.h']:
        shutil.copyfile(SRC / name, module / name)
    subprocess.run(['make', '-C', str(shared.parent / 'official-source/linux-kernel'),
                    'O=' + str(prepared), 'ARCH=arm64', 'CROSS_COMPILE=aarch64-linux-gnu-',
                    'M=' + str(module), '-j2', 'modules'], env=env, check=True)
    path = module / 'a7m5_tee_transport.ko'
    with path.open('rb') as stream:
        elf = ELFFile(stream)
        if elf['e_machine'] != 'EM_AARCH64' or elf['e_type'] != 'ET_REL':
            raise ValueError('TEE module ELF identity')
        undefined = [s.name for s in elf.get_section_by_name('.symtab').iter_symbols()
                     if s.name and s['st_shndx'] == 'SHN_UNDEF']
        if any(n not in catalog or catalog[n].get('namespace') for n in undefined):
            raise ValueError('Unknown/namespaced TEE module imports')
        permitted_gpl = {'tee_device_alloc', 'tee_device_register', 'tee_device_unregister', '__get_task_comm'}
        actual_gpl = {n for n in undefined if catalog[n]['kind'] == 'EXPORT_SYMBOL_GPL'}
        if actual_gpl != permitted_gpl or any(catalog[n]['kind'] not in ('EXPORT_SYMBOL', 'EXPORT_SYMBOL_GPL') for n in undefined):
            raise ValueError('Only the three standard GPL TEE APIs and locked task-name accessor are allowed: ' + repr(actual_gpl))
        info = elf.get_section_by_name('.modinfo').data()
        if (b'vermagic=5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64\0' not in info or
                b'license=GPL\0' not in info or b'version=1\0' not in info):
            raise ValueError('TEE module vermagic/license/version changed')
    if sources != {str(p.relative_to(ROOT)): digest(p) for p in SRC.iterdir() if p.is_file()}:
        raise ValueError('TEE sources changed while building')
    record = {'status': 'passed', 'profile': 'virtual-tee-unavailable-v1', 'sources': sources,
              'artifact': {'path': str(path.relative_to(ROOT)), 'sha256': digest(path), 'bytes': path.stat().st_size},
              'undefined': undefined, 'GPL_dependencies': sorted(actual_gpl), 'prepared_inputs': guarded,
              'host_policy_checks': ['O2', 'ASanUBSan'], 'real_context_and_RAM_native_verified': False,
              'TA_available': False, 'cipher_executed': False, 'physical_secure_world': False, 'vm_started': False}
    (OUT / 'build-receipt.json').write_text(json.dumps(record, indent=2) + '\n')
    print('VTEE_BUILD_PASS', record['artifact']['sha256'])


if __name__ == '__main__':
    main()
