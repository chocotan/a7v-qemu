#!/usr/bin/env python3
"""Host tests + external-module build only; no prepare, VM, or shared-tree writes."""
import sys
sys.dont_write_bytecode = True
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
OUT = ROOT / 'runtime/research/boot-factor-build'
SHARED = ROOT / 'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
PREP = OUT / 'kernel-build'
KERNEL = SHARED.parent / 'official-source/linux-kernel'
OSAL = ROOT / 'runtime/original-usr/kmod/osal_uipc.ko'
OSAL_SHA = '0fcc08d7043599458a1c59ab850a44950ed7ed215c83ef071ef971293c6765f0'
VERMAGIC = '5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def save(name, data):
    (OUT / name).write_text(json.dumps(data, indent=2, ensure_ascii=False) + '\n')

def inventory(root):
    return {str(p.relative_to(root)): 'symlink:' + os.readlink(p) if p.is_symlink() else sha(p)
            for p in sorted(root.rglob('*')) if p.is_file() or p.is_symlink()}

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name in ['tmp', 'logs', 'module', 'kikilog']:
        (OUT / name).mkdir(exist_ok=True)
    receipt = OUT / 'build-receipt.json'
    if receipt.exists():
        number = len(list(OUT.glob('previous-build-*.json'))) + 1
        shutil.copyfile(receipt, OUT / f'previous-build-{number:03d}.json')
    shared_before = inventory(SHARED)
    evidence_before = {name: inventory(ROOT / 'runtime/research' / name)
                       for name in ['sequence-first-fatal', 'boot-record-contract']}
    save('build-receipt.json', {'status': 'in_progress', 'vm_started': False})
    try:
        result = build()
    finally:
        unchanged = shared_before == inventory(SHARED)
        history_unchanged = evidence_before == {name: inventory(ROOT / 'runtime/research' / name)
                                               for name in evidence_before}
        save('shared-prepared-integrity.json', {
            'all_files_and_symlinks_unchanged': unchanged, 'before': shared_before,
            'bounded_history_all_files_and_symlinks_unchanged': history_unchanged,
            'history_before': evidence_before, 'modules_prepare_repeated': False, 'vm_started': False})
        assert unchanged and history_unchanged, 'shared prepared or bounded evidence changed'
    result['shared_prepared_all_files_and_symlinks_unchanged'] = True
    result['bounded_evidence_unchanged'] = True
    save('build-receipt.json', result)
    print('BOOT_FACTOR_BUILD_PASS', result['artifact']['sha256'], flush=True)

def build():
    env = {k: v for k, v in os.environ.items() if not k.startswith(('KBUILD_', 'KCONFIG_')) and k not in
           {'ARCH', 'CROSS_COMPILE', 'CC', 'CFLAGS', 'CPPFLAGS', 'LDFLAGS', 'KCFLAGS', 'MAKEFLAGS', 'MFLAGS', 'LLVM', 'LLVM_IAS'}}
    env.update(LC_ALL='C', TMPDIR=str(OUT / 'tmp'), PYTHONDONTWRITEBYTECODE='1')
    def run(label, args):
        name = f'{len(list((OUT / "logs").glob("*.json"))) + 1:03d}-{label}'
        result = subprocess.run(args, cwd=OUT, env=env, capture_output=True, text=True)
        (OUT / 'logs' / (name + '.stdout')).write_text(result.stdout)
        (OUT / 'logs' / (name + '.stderr')).write_text(result.stderr)
        save('logs/' + name + '.json', {'command': args, 'returncode': result.returncode})
        print(label, result.returncode, flush=True)
        result.check_returncode()
        return result.stdout

    baseline = json.loads((ROOT / 'runtime/research/kikilog-build/build-receipt.json').read_text())
    helper = ROOT / 'source/services/kikilog/build.py'
    shared_abi = ROOT / 'source/services/kikilog/native_abi.h'
    for path in [helper, shared_abi]:
        assert sha(path) == baseline['sources'][str(path.relative_to(ROOT))]
    spec = importlib.util.spec_from_file_location('bf_readonly_build_helpers', helper)
    helpers = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helpers)
    before = {p: sha(SHARED / p) for p in baseline['prepared_inputs']}
    assert before == baseline['prepared_inputs']
    if not PREP.exists():
        shutil.copytree(SHARED, PREP, symlinks=True)
    assert {p: sha(PREP / p) for p in before} == before
    config = (PREP / '.config').read_text()
    for field in ['CONFIG_PREEMPT_RT=y', 'CONFIG_SMP=y', 'CONFIG_MODULE_UNLOAD=y',
                  '# CONFIG_MODVERSIONS is not set', '# CONFIG_MODULE_SIG is not set']:
        assert field in config, field
    assert (PREP / 'include/config/kernel.release').read_text().strip() == VERMAGIC.split()[0]
    assert sha(OSAL) == OSAL_SHA
    kernel_catalog, _, _ = helpers.kernel_export_catalog()
    catalog = dict(kernel_catalog)
    exports = set()
    with OSAL.open('rb') as stream:
        elf = ELFFile(stream)
        syms = elf.get_section_by_name('.symtab')
        values = {s.name: int(s['st_value']) for s in syms.iter_symbols() if s.name and s['st_shndx'] != 'SHN_UNDEF'}
        def cstring(symbol, addend):
            data = elf.get_section(symbol['st_shndx']).data()
            at = int(symbol['st_value']) + addend
            return data[at:data.index(b'\0', at)].decode('ascii')
        for section_name, kind in [('.rela__ksymtab', 'EXPORT_SYMBOL'), ('.rela__ksymtab_gpl', 'EXPORT_SYMBOL_GPL')]:
            section = elf.get_section_by_name(section_name)
            if section is None:
                continue
            records = {}
            for relocation in section.iter_relocations():
                records.setdefault(relocation['r_offset'] // 12, {})[relocation['r_offset'] % 12] = relocation
            for index, record in records.items():
                assert set(record) == {0, 4, 8}
                target = syms.get_symbol(record[0]['r_info_sym'])
                name = cstring(syms.get_symbol(record[4]['r_info_sym']), record[4]['r_addend'])
                namespace = cstring(syms.get_symbol(record[8]['r_info_sym']), record[8]['r_addend'])
                assert name == target.name and record[0]['r_info_type'] == 261 and name not in catalog
                catalog[name] = {'kind': kind, 'namespace': namespace, 'provider': 'osal_uipc',
                                 'verified_section': section_name, 'record': index, 'source_sha256': OSAL_SHA}
                if kind == 'EXPORT_SYMBOL' and not namespace:
                    exports.add(name)
        native_path = ROOT / 'runtime/research/kikilog-build/native-abi.json'
        native = json.loads(native_path.read_text())
        assert native['source_sha256'] == OSAL_SHA
        wanted = {name: native['functions'][name] for name in ['osal_reg_sync_msg_queue_cb',
                  'osal_unreg_msg_queue_cb', 'osal_msg_size', 'osal_get_msg_src', 'osal_stat_msgq']}
        for name, offset in wanted.items():
            assert name in exports and values[name] == offset, name
    save('native-abi.json', {'provider_sha256': OSAL_SHA, 'functions': wanted,
         'source_evidence_sha256': sha(native_path), 'shared_header_sha256': sha(shared_abi),
         'qid': '0x80924127', 'source': '0xa5a5a5a5', 'body_bytes': 40, 'command': '0x00920111',
         'callback': 'void(void *borrowed_body, void *context); registration has four arguments',
         'borrowed_body_freed_by_original_caller': True, 'business_error_slot_verified': False,
         'native_void_callback_transport_error_return_available': False, 'native_qid_pin_verified': False})
    prior = ROOT / 'runtime/research/boot-record-contract'
    validation = json.loads((prior / 'validation.json').read_text())
    assert sha(prior / 'bootrecord_domains.c') == validation['source_sha256'] == '0c238ff32b6f1facbc8406b4cb473f27411ddd0bc58bf4ba08976c517790e33c'
    assert sha(prior / 'evidence.json') == validation['outputs']['evidence.json']
    save('handoff.json', {'authoritative': 'source/services/boot-factor/',
         'bounded_domain_source_sha256': sha(prior / 'bootrecord_domains.c'),
         'evidence': {str(p.relative_to(ROOT)): sha(p) for p in [prior / 'evidence.json',
             prior / 'next/evidence.json', ROOT / 'runtime/research/sequence-first-fatal/evidence.json']},
         'domain_projection_only': True, 'previous_91_cases_repeated': False,
         'complete_deployment_record_chosen': False, 'Sony_physical_enums_verified': False})
    # uint module parameters use the prepared kernel's range-checking kstrtouint, not casts.
    params = KERNEL / 'kernel/params.c'
    param_text = params.read_text()
    assert 'STANDARD_PARAM_DEF(uint,\tunsigned int,\t\t"%u",\t\tkstrtouint);' in param_text
    assert 'if (*num == max)' in param_text and '(*num)++;' in param_text
    save('parameter-abi.json', {'kernel_params_c_sha256': sha(params), 'array_type': 'uint',
         'array_capacity': 9, 'required_count': 9, 'parser': 'kstrtouint',
         'overflow_checked_before_u32_store': True, 'no_default_record': True})
    module = OUT / 'module'
    for path in SRC.iterdir():
        if path.suffix in ('.c', '.h') or path.name == 'Makefile':
            target = module / path.name
            if not target.exists() or target.read_bytes() != path.read_bytes():
                shutil.copyfile(path, target)
    shutil.copyfile(shared_abi, OUT / 'kikilog/native_abi.h')
    extra = OUT / 'osal_uipc.symvers'
    extra.write_text(''.join(f'0x00000000\t{name}\tosal_uipc\tEXPORT_SYMBOL\t\n' for name in sorted(exports)))
    test = ROOT / 'tests/boot-factor/test_service.c'
    host_sources = {str(p.relative_to(ROOT)): sha(p) for p in [test, SRC / 'core.c', SRC / 'core.h']}
    host_path = OUT / 'host-receipt.json'
    previous_host = json.loads(host_path.read_text()) if host_path.exists() else {}
    reusable = (previous_host.get('passed') and previous_host.get('sources') == host_sources
                and len(previous_host.get('artifacts', {})) == 2
                and all((OUT / p).exists() and sha(OUT / p) == value
                        for p, value in previous_host.get('artifacts', {}).items()))
    if reusable:
        print('host exact core/test/artifact receipt reused', flush=True)
    else:
        artifacts = {}
        for label, flags in [('host', ['-O2', '-pedantic']),
                             ('sanitized', ['-O2', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer'])]:
            binary = OUT / ('test-service-' + label)
            run(label + '-compile', ['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-pthread', *flags,
                '-I' + str(SRC), str(test), str(SRC / 'core.c'), '-o', str(binary)])
            assert 'BOOT_FACTOR_HOST_PASS ' in run(label + '-test', [str(binary)])
            artifacts[binary.name] = sha(binary)
        save('host-receipt.json', {'passed': True, 'O2_and_ASan_UBSan': True,
             'artifacts': artifacts, 'sources': host_sources,
             'pthread_and_fork_actual': True, 'exec_identity_change_modeled': True,
             'native_callback_executed': False, 'native_unregister_executed': False})
    command = ['make', '-C', str(KERNEL), 'O=' + str(PREP), 'ARCH=arm64',
               'CROSS_COMPILE=aarch64-linux-gnu-', 'M=' + str(module), 'KBUILD_EXTRA_SYMBOLS=' + str(extra), '-j4']
    run('external-module', command + ['modules'])
    run('actor-abi-probe', command + ['actor_abi_probe.o'])
    actor = helpers.object_constants(module / 'actor_abi_probe.o')
    old_actor_path = ROOT / 'runtime/research/kikilog-build/actor-abi.json'
    old_actor = json.loads(old_actor_path.read_text())
    for name, value in actor.items():
        assert old_actor['compiled_offsets'][name.replace('bf_', 'kl_', 1)] == value, name
    save('actor-abi.json', {'compiled_offsets': actor, 'matches_existing_verified_actor': True,
         'existing_receipt_sha256': sha(old_actor_path), 'saved_cookie_dereference': False,
         'first_valid_sync_query_binds_owner': True, 'native_qid_pin_verified': False})
    artifact = module / 'a7m5_boot_factor.ko'
    with artifact.open('rb') as stream:
        elf = ELFFile(stream)
        assert elf['e_machine'] == 'EM_AARCH64' and elf['e_type'] == 'ET_REL'
        assert not elf.get_section_by_name('__versions')
        metadata = elf.get_section_by_name('.modinfo').data().split(b'\0')
        for field in [b'license=GPL', b'version=2', b'depends=osal_uipc', ('vermagic=' + VERMAGIC).encode()]:
            assert field in metadata, field
        assert elf.get_section_by_name('.gnu.linkonce.this_module')['sh_size'] == actor['bf_module_size']
        undefined = sorted({s.name for s in elf.get_section_by_name('.symtab').iter_symbols()
                            if s.name and s['st_shndx'] == 'SHN_UNDEF'})
        relocations = elf.get_section_by_name('.rela.gnu.linkonce.this_module')
        syms = elf.get_section(relocations['sh_link'])
        bindings = {hex(r['r_offset']): syms.get_symbol(r['r_info_sym']).name for r in relocations.iter_relocations()}
        assert bindings[hex(actor['bf_module_init'])] == 'init_module'
        assert bindings[hex(actor['bf_module_exit'])] == 'cleanup_module'
    ordinary = helpers.ordinary_dependencies(undefined, catalog)
    save('export-class-audit.json', {'all_ordinary': ordinary,
         'symbols': {name: catalog.get(name) for name in undefined}, 'proprietary_dependency': 'osal_uipc',
         'taint_inheritance_expected': True, 'license_or_export_modification': False})
    assert ordinary, 'nonordinary or unclassified dependencies'
    assert not any(name.startswith(('Backup_', 'osal_valloc', 'osal_snd', 'osal_free', 'osal_set_msg')) for name in undefined)
    assert set(wanted) <= set(undefined)
    assert {p: sha(PREP / p) for p in before} == before
    assert sha(OSAL) == OSAL_SHA and sha(shared_abi) == sha(OUT / 'kikilog/native_abi.h')
    run('module-readelf', ['aarch64-linux-gnu-readelf', '-hW', '-SW', '-p', '.modinfo', '-sW', str(artifact)])
    return {'status': 'host_and_cross_build_passed', 'artifact': {
        'path': str(artifact.relative_to(ROOT)), 'sha256': sha(artifact), 'size': artifact.stat().st_size},
        'sources': {str(p.relative_to(ROOT)): sha(p) for p in [*SRC.iterdir(), test] if p.is_file()},
        'undefined': undefined, 'all_undefined_ordinary_exports': True, 'vermagic': VERMAGIC,
        'module_field_bindings': bindings, 'prepared_inputs': before, 'private_prepared_copy_used': True,
        'modules_prepare_repeated': False, 'full_kernel_build': False, 'host_verified': True,
        'explicit_nine_word_deployment_record_chosen': False, 'native_qid_pin_verified': False,
        'module_guest_loaded': False, 'original_ap_consumed': False, 'native_unregister_verified': False,
        'GUI': False, 'power_hw': False, 'physical_record': False, 'vm_started': False}

if __name__ == '__main__':
    try:
        main()
    except Exception as error:
        if OUT.exists():
            number = len(list(OUT.glob('failure-*.json'))) + 1
            failure = {'error': repr(error), 'vm_started': False}
            save(f'failure-{number:03d}.json', failure)
            save('build-receipt.json', {'status': 'failed', **failure, 'evidence': f'failure-{number:03d}.json'})
        raise
