#!/usr/bin/env python3
"""Host checks and one external-module ABI build; no prepare, VM, or deployment."""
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
OUT = ROOT / 'runtime/research/stream2-build'
SHARED = ROOT / 'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
PREP = OUT / 'kernel-build'
KERNEL = SHARED.parent / 'official-source/linux-kernel'
CONTRACT = ROOT / 'runtime/research/mpr-startup'
VERMAGIC = '5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'
VERSION = 2
LEASE_EXPORTS = {f'a7m5_stream2_cap_{name}' for name in ['claim', 'read', 'write', 'publish', 'release']}
HISTORY = OUT / 'v1-history'
PUBLIC = ROOT / 'runtime/research/cp-public-interface'
ORIGINALS = {
    'runtime/original-usr/lib/libmpr.so': '23a1cdbc1b93f49cfc921044d57dc4945619606d4ae98cdcd680c88a0449d88a',
    'runtime/original-usr/kmod/stream2.ko': '6118abc3c95cad4717052dfd19103a380450a96e46afee366a408ae88a5f7cb7',
}

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def save(name, data):
    (OUT / name).write_text(json.dumps(data, indent=2, ensure_ascii=False) + '\n')

def inventory(path):
    return {str(p.relative_to(path)): 'symlink:' + os.readlink(p) if p.is_symlink() else sha(p)
            for p in sorted(path.rglob('*')) if p.is_file() or p.is_symlink()}

def source_contract(run):
    for name, wanted in ORIGINALS.items():
        assert sha(ROOT / name) == wanted, name
    resource = json.loads((CONTRACT / 'resource-contract.json').read_text())
    assert resource['identity_sha256'] == ORIGINALS['runtime/original-usr/lib/libmpr.so']
    assert resource['fixed_window_logical'] == ['0x640000000', '0x660000000']
    layout = json.loads((CONTRACT / 'layout.json').read_text())
    wanted = [('primary', 0x2f2000000, 0x1000), ('combined', 0x2f2010000, 0x4000),
              ('window_alias_backing', 0x250000000, 0x20000000)]
    for role, base, length in wanted:
        span = next(row for row in layout['candidate'] if row['role'] == role)
        assert int(span['base'], 16) == base and int(span['length'], 16) == length
        assert all(not (base < int(row['base'], 16) + int(row['length'], 16) and
                       int(row['base'], 16) < base + length) for row in layout['forbidden'])
    mapper = json.loads((CONTRACT / 'map-helper-bytes.json').read_text())
    with (ROOT / 'runtime/original-usr/lib/libmpr.so').open('rb') as stream:
        elf = ELFFile(stream)
        address = int(mapper['elf_vaddr'], 16)
        segment = next(p for p in elf.iter_segments() if p['p_type'] == 'PT_LOAD' and
                       p['p_vaddr'] <= address < p['p_vaddr'] + p['p_filesz'])
        start = address - segment['p_vaddr']
        raw = segment.data()[start:start + mapper['bytes']]
        assert raw.hex() == mapper['hex'] and hashlib.sha256(raw).hexdigest() == mapper['sha256']
        imports = {s.name for s in elf.get_section_by_name('.dynsym').iter_symbols()
                   if s.name and s['st_shndx'] == 'SHN_UNDEF'}
        assert {'open', 'ioctl', 'mmap', '__assert_fail', 'Backup_nread'} <= imports
    windows = []
    with (ROOT / 'runtime/original-usr/kmod/stream2.ko').open('rb') as stream:
        elf = ELFFile(stream)
        text = elf.get_section_by_name('.text')
        syms = elf.get_section_by_name('.symtab')
        undefined = sorted({s.name for s in syms.iter_symbols() if s.name and s['st_shndx'] == 'SHN_UNDEF'})
        for start, end, label in [(0, 0x1cc, 'mmap concatenation and exact total'),
                                  (0x1cc, 0x250, 'UDIF wrapper command plus direct user pointer'),
                                  (0x394, 0x540, '16B copy and terminator')]:
            raw = text.data()[start:end]
            windows.append({'section': '.text', 'offset': hex(start), 'bytes': len(raw),
                            'file_offset': hex(text['sh_offset'] + start), 'label': label,
                            'sha256': hashlib.sha256(raw).hexdigest(), 'hex': raw.hex()})
    run('original-mapper', ['aarch64-linux-gnu-objdump', '-d', '--start-address=0x34fb68',
                          '--stop-address=0x34fda0', str(ROOT / 'runtime/original-usr/lib/libmpr.so')])
    run('original-stream2', ['aarch64-linux-gnu-objdump', '-dr', str(ROOT / 'runtime/original-usr/kmod/stream2.ko')])
    shared_path = CONTRACT / 'shared-mon/shared-layout.json'
    shared = json.loads(shared_path.read_text())
    assert shared['global_base'] == '0x201000000' and shared['global_length'] == '0x1000000'
    assert shared['keep_current_global_ids'] and shared['old_independent_small_area_proposal_withdrawn']
    assert not shared['first_two_mpr_domains_full_init_sufficiency_verified']
    save('native-contract.json', {
        'originals': ORIGINALS, 'mapper_window_sha256': mapper['sha256'],
        'original_stream2_windows': windows,
        'E_imports': {'mpr_file_operations': sorted(imports & {'open', 'close', 'ioctl', 'mmap', 'munmap'}),
                      'mpr_resource_import': 'Backup_nread', 'stream2_undefined': undefined},
        'ioctl': {'command': '0xc0047805', 'encoded_size': 4, 'actual_first_request_bytes': 32,
                  'argument': 'direct native user pointer, not pointer-to-pointer',
                  'pair': ['little-endian u64 logical_base', 'little-endian u64 length'],
                  'terminator': [0, 0], 'max_nonterminal_pairs': 16},
        'mmap': {'protection': 3, 'flags': 1, 'offset': 0, 'total_length_exact': True,
                 'concatenation': 'pair order; virtual offset accumulates previous lengths'},
        'original_empty_table_accepted': True, 'candidate_empty_table_policy': 'reject EINVAL',
        'original_ioctl_also_accepted_7806_7807': True, 'candidate_only_7805': True,
        'candidate': {role: {'base': hex(base), 'length': hex(length)} for role, base, length in wanted},
        'fa0028_fa005d_modified': False, 'no_fourth_small_pool': True,
        'global_fixed_area': {'base': shared['global_base'], 'length': shared['global_length'],
                              'evidence_sha256': sha(shared_path), 'existing_mem_provider_only': True},
        'explicit_first_two_lengths_supported': True, 'first_two_business_minimum_known': False,
        'guest_consumed': False})

def module_exports(elf):
    symbols = elf.get_section_by_name('.symtab')
    def cstring(relocation):
        symbol = symbols.get_symbol(relocation['r_info_sym'])
        data = elf.get_section(symbol['st_shndx']).data()
        at = symbol['st_value'] + relocation['r_addend']
        return data[at:data.index(b'\0', at)].decode('ascii')
    exports = {}
    for section_name, kind in [('.rela__ksymtab', 'EXPORT_SYMBOL'),
                                ('.rela__ksymtab_gpl', 'EXPORT_SYMBOL_GPL')]:
        section = elf.get_section_by_name(section_name)
        if section is None:
            continue
        records = {}
        for relocation in section.iter_relocations():
            records.setdefault(relocation['r_offset'] // 12, {})[relocation['r_offset'] % 12] = relocation
        for index, record in records.items():
            assert set(record) == {0, 4, 8}
            target = symbols.get_symbol(record[0]['r_info_sym'])
            name, namespace = cstring(record[4]), cstring(record[8])
            assert name == target.name and record[0]['r_info_type'] == 261 and name not in exports
            exports[name] = {'kind': kind, 'namespace': namespace, 'provider': 'a7m5_stream2_memory',
                             'section': section_name, 'record': index}
    return exports

def lease_host_checks(run):
    paths = [ROOT / 'tests/stream2/test_lease.c', SRC / 'table_lease_core.c', SRC / 'table_lease_core.h',
             SRC / 'table_lease.h', SRC / 'core.c', SRC / 'core.h']
    sources = {str(p.relative_to(ROOT)): sha(p) for p in paths}
    receipt = OUT / 'lease-host-receipt.json'
    previous = json.loads(receipt.read_text()) if receipt.exists() else {}
    if (previous.get('passed') and previous.get('sources') == sources and
        set(previous.get('runs', {})) == {'host', 'sanitized'} and
        all((OUT / ('test-lease-' + label)).exists() and
            sha(OUT / ('test-lease-' + label)) == row['artifact_sha256']
            for label, row in previous['runs'].items())):
        print('lease exact core/test/artifact receipt reused', flush=True)
        return
    results = {}
    for label, flags in [('host', ['-O2', '-pedantic']),
                         ('sanitized', ['-O2', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer'])]:
        binary = OUT / ('test-lease-' + label)
        run('lease-' + label + '-compile', ['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-pthread', *flags,
            '-I' + str(SRC), str(paths[0]), str(SRC / 'table_lease_core.c'), str(SRC / 'core.c'), '-o', str(binary)])
        output = run('lease-' + label + '-test', [str(binary)])
        assert output.startswith('STREAM2_LEASE_HOST_PASS ')
        results[label] = {'artifact_sha256': sha(binary),
                          'result': json.loads(output.removeprefix('STREAM2_LEASE_HOST_PASS '))}
    save('lease-host-receipt.json', {'passed': True, 'O2_and_ASan_UBSan': True,
         'sources': sources, 'runs': results, 'legacy_counts_not_added': True,
         'kernel_vmap_executed': False, 'native_module_self_pin_executed': False})

def lease_client_checks(run, command, exports, catalog):
    client = OUT / 'lease-client'
    client.mkdir(exist_ok=True)
    for source, target in [(ROOT / 'tests/stream2/lease_client_abi.c', client / 's2_lease_client_abi.c'),
                           (SRC / 'table_lease.h', client / 'table_lease.h')]:
        if not target.exists() or source.read_bytes() != target.read_bytes():
            shutil.copyfile(source, target)
    makefile = client / 'Makefile'
    text = 'obj-m += s2_lease_client_abi.o\nccflags-y += -Wall -Werror\n'
    if not makefile.exists() or makefile.read_text() != text:
        makefile.write_text(text)
    args = [arg for arg in command if not arg.startswith('M=')]
    run('lease-client-module', args + ['M=' + str(client),
        'KBUILD_EXTRA_SYMBOLS=' + str(OUT / 'module/Module.symvers'), 'modules'])
    artifact = client / 's2_lease_client_abi.ko'
    with artifact.open('rb') as stream:
        elf = ELFFile(stream)
        metadata = elf.get_section_by_name('.modinfo').data().split(b'\0')
        assert b'depends=a7m5_stream2_memory' in metadata
        assert ('vermagic=' + VERMAGIC).encode() in metadata
        undefined = {s.name for s in elf.get_section_by_name('.symtab').iter_symbols()
                     if s.name and s['st_shndx'] == 'SHN_UNDEF'}
        assert LEASE_EXPORTS <= undefined
        combined = {**catalog, **exports}
        assert all(combined[name]['kind'] == 'EXPORT_SYMBOL' and not combined[name]['namespace']
                   for name in undefined)
    save('lease-client-abi.json', {'artifact_sha256': sha(artifact), 'undefined': sorted(undefined),
         'normal_dependency': 'a7m5_stream2_memory', 'ordinary_exports_only': True,
         'normal_kernel_symbol_imports': True, 'application_import_slots_modified': False,
         'runtime_loading_refused': True, 'guest_loaded': False})

def build():
    env = {k: v for k, v in os.environ.items() if not k.startswith(('KBUILD_', 'KCONFIG_')) and k not in
           {'ARCH', 'CROSS_COMPILE', 'CC', 'CFLAGS', 'CPPFLAGS', 'LDFLAGS', 'KCFLAGS',
            'MAKEFLAGS', 'MFLAGS', 'LLVM', 'LLVM_IAS'}}
    env.update(LC_ALL='C', TMPDIR=str(OUT / 'tmp'), PYTHONDONTWRITEBYTECODE='1')
    def run(label, args):
        stem = f'{len(list((OUT / "logs").glob("*.json"))) + 1:03d}-{label}'
        result = subprocess.run(args, cwd=OUT, env=env, capture_output=True, text=True)
        (OUT / 'logs' / (stem + '.stdout')).write_text(result.stdout)
        (OUT / 'logs' / (stem + '.stderr')).write_text(result.stderr)
        save('logs/' + stem + '.json', {'command': args, 'returncode': result.returncode})
        print(label, result.returncode, flush=True)
        result.check_returncode()
        return result.stdout
    baseline = json.loads((ROOT / 'runtime/research/kikilog-build/build-receipt.json').read_text())
    helper = ROOT / 'source/services/kikilog/build.py'
    assert sha(helper) == baseline['sources'][str(helper.relative_to(ROOT))]
    spec = importlib.util.spec_from_file_location('stream2_readonly_build_helpers', helper)
    helpers = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helpers)
    catalog, kernel_raw, kernel_symbols = helpers.kernel_export_catalog()
    preflight_names = ['vmap', 'vunmap', 'try_module_get', 'module_put']
    preflight_ok = helpers.ordinary_dependencies(preflight_names, catalog)
    save('lease-export-preflight.json', {'ordinary': preflight_ok,
         'symbols': {name: catalog.get(name) for name in preflight_names},
         'license_modified': False, 'vm_started': False})
    assert preflight_ok, 'stop: vmap/vunmap or module reference dependency is not ordinary'
    guarded = baseline['prepared_inputs']
    assert {p: sha(SHARED / p) for p in guarded} == guarded
    if not PREP.exists():
        shutil.copytree(SHARED, PREP, symlinks=True)
    assert {p: sha(PREP / p) for p in guarded} == guarded
    config = (PREP / '.config').read_text()
    for item in ['CONFIG_PREEMPT_RT=y', 'CONFIG_SMP=y', 'CONFIG_MODULE_UNLOAD=y',
                 '# CONFIG_MODVERSIONS is not set', '# CONFIG_MODULE_SIG is not set',
                 '# CONFIG_MEMORY_HOTPLUG is not set', 'CONFIG_SNSC_MEMORY_RESERVE_SUPPORT=y',
                 'CONFIG_SNSC_MAX_RESERVE_AREA=32', 'CONFIG_ARM64_4K_PAGES=y']:
        assert item in config, item
    assert (PREP / 'include/config/kernel.release').read_text().strip() == VERMAGIC.split()[0]
    source_contract(run)
    params = KERNEL / 'kernel/params.c'
    assert 'kstrtoull' in params.read_text()
    memrsv = KERNEL / 'mm/memrsv.c'
    arm_init = KERNEL / 'arch/arm64/mm/init.c'
    assert 'early_param("memrsv", parse_memrsv);' in memrsv.read_text()
    assert 'memblock_reserve(start, size)' in memrsv.read_text()
    assert 'type = MT_NORMAL_NC;' in arm_init.read_text()
    assert 'WRITE_ONCE(me->self_exec_id, me->self_exec_id + 1);' in (KERNEL / 'fs/exec.c').read_text()
    assert '.proc_read_iter = seq_read_iter,' in (KERNEL / 'fs/proc/generic.c').read_text()
    save('parameter-abi.json', {'arrays': {'type': 'ullong', 'parser': 'kstrtoull', 'required_count': 3},
         'scalar_parameters': ['ui_memory_only=1', 'logical_alias=0x640000000', 'logical_size=0x20000000'],
         'no_parameter_defaults_accepted': True, 'kernel_params_sha256': sha(params),
         'reservation_source_sha256': sha(memrsv), 'cache_source_sha256': sha(arm_init),
         'tokens': ['memrsv=0x1000@0x2f2000000:uc', 'memrsv=0x4000@0x2f2010000:uc',
                    'memrsv=0x20000000@0x250000000:uc'],
         'reservation_proof': 'actual procfs cmdline whole tokens plus every backing PFN PageReserved in present boot sections',
         'dt_model': 'A7M5 isolated QEMU bring-up', 'dt_ddr': ['0x200000000', '0x300000000'],
         'ordinary_export_policy_unchanged': True})
    test = ROOT / 'tests/stream2/test_service.c'
    host_path = OUT / 'host-receipt.json'
    host_sources = {str(p.relative_to(ROOT)): sha(p) for p in [test, SRC / 'core.c', SRC / 'core.h']}
    previous_host = json.loads(host_path.read_text()) if host_path.exists() else {}
    reusable = (previous_host.get('passed') and previous_host.get('sources') == host_sources and
                set(previous_host.get('runs', {})) == {'host', 'sanitized'} and
                all((OUT / ('test-service-' + label)).exists() and
                    sha(OUT / ('test-service-' + label)) == result['artifact_sha256']
                    for label, result in previous_host.get('runs', {}).items()))
    if reusable:
        print('host exact core/test/artifact receipt reused', flush=True)
    else:
        host_results = {}
        for label, flags in [('host', ['-O2', '-pedantic']),
                             ('sanitized', ['-O2', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer'])]:
            binary = OUT / ('test-service-' + label)
            run(label + '-compile', ['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-pthread', *flags,
                '-I' + str(SRC), str(test), str(SRC / 'core.c'), '-o', str(binary)])
            output = run(label + '-test', [str(binary)])
            assert output.startswith('STREAM2_HOST_PASS ')
            host_results[label] = {'artifact_sha256': sha(binary),
                                   'result': json.loads(output.removeprefix('STREAM2_HOST_PASS '))}
        save('host-receipt.json', {'passed': True, 'O2_and_ASan_UBSan': True, 'runs': host_results,
             'sources': host_sources, 'native_kernel_mmap_executed': False, 'exec_actor_change_modeled': True})
    lease_host_checks(run)
    module = OUT / 'module'
    assert 'selfcheck' not in (SRC / 'Makefile').read_text()
    for p in SRC.iterdir():
        if p.suffix in ('.c', '.h') or p.name == 'Makefile':
            if not (module / p.name).exists() or p.read_bytes() != (module / p.name).read_bytes():
                shutil.copyfile(p, module / p.name)
    command = ['make', '-C', str(KERNEL), 'O=' + str(PREP), 'ARCH=arm64',
               'CROSS_COMPILE=aarch64-linux-gnu-', 'M=' + str(module), '-j4']
    run('external-module-and-actor', command + ['modules', 'actor_abi_probe.o'])
    actor = helpers.object_constants(module / 'actor_abi_probe.o')
    previous_actor = json.loads((ROOT / 'runtime/research/kikilog-build/actor-abi.json').read_text())
    for name, value in actor.items():
        if name != 's2_task_self_exec_id' and not name.startswith('s2_cap_'):
            assert value == previous_actor['compiled_offsets'][name.replace('s2_', 'kl_', 1)], name
    expected_cap = {'s2_cap_version': 1, 's2_cap_size': 32, 's2_cap_generation': 0,
                    's2_cap_logical': 8, 's2_cap_physical': 16, 's2_cap_bytes': 24,
                    's2_cap_table_bytes': 0x4014}
    assert {name: actor[name] for name in expected_cap} == expected_cap
    assert actor['s2_task_self_exec_id'] > actor['s2_task_start_boottime']
    save('actor-abi.json', {'compiled_offsets': actor, 'matches_existing_actor_and_module_layout': True,
         'self_exec_id_increment_source_sha256': sha(KERNEL / 'fs/exec.c'),
         'saved_cookie_dereference': False, 'fork_and_exec_inherited_fd_rejected': True,
         'same_tgid_threads_allowed': True, 'native_actor_execution': False})
    artifact = module / 'a7m5_stream2_memory.ko'
    with artifact.open('rb') as stream:
        elf = ELFFile(stream)
        assert elf['e_machine'] == 'EM_AARCH64' and elf['e_type'] == 'ET_REL'
        assert not elf.get_section_by_name('__versions')
        metadata = elf.get_section_by_name('.modinfo').data().split(b'\0')
        for field in [b'license=GPL', f'version={VERSION}'.encode(), b'depends=', ('vermagic=' + VERMAGIC).encode()]:
            assert field in metadata, field
        assert elf.get_section_by_name('.gnu.linkonce.this_module')['sh_size'] == actor['s2_module_size']
        syms = elf.get_section_by_name('.symtab')
        undefined = sorted({s.name for s in syms.iter_symbols() if s.name and s['st_shndx'] == 'SHN_UNDEF'})
        relocations = elf.get_section_by_name('.rela.gnu.linkonce.this_module')
        symbols = elf.get_section(relocations['sh_link'])
        bindings = {hex(r['r_offset']): symbols.get_symbol(r['r_info_sym']).name for r in relocations.iter_relocations()}
        assert bindings[hex(actor['s2_module_init'])] == 'init_module'
        assert bindings[hex(actor['s2_module_exit'])] == 'cleanup_module'
        exports = module_exports(elf)
        assert set(exports) == LEASE_EXPORTS and helpers.ordinary_dependencies(exports, exports)
    old_module = json.loads((HISTORY / 'build-receipt.json').read_text())
    assert len(old_module['undefined']) == 34 and set(old_module['undefined']) <= set(undefined)
    save('table-lease-abi.json', {'version': 1, 'compiled_layout': expected_cap, 'exports': exports,
         'module_version': VERSION, 'kernel_view_bytes': 0x5000, 'kernel_view_pages': 5,
         'module_guest_loaded': False, 'kernel_vmap_executed': False})
    assert actor['s2_task_self_exec_id'] == 0x720
    assert kernel_symbols['begin_new_exec'] == 0x1bb3dc
    exec_raw = kernel_raw[0x1bb8a8:0x1bb8bc]
    assert exec_raw.hex() == 'a29243f9e00315aa0100805242040091a29203f9'
    save('exec-generation-proof.json', {'kernel_image_sha256': sha(ROOT / 'runtime/imports/dev/vmlinux.bin'),
         'function': 'begin_new_exec', 'function_offset': '0x1bb3dc', 'window_offset': '0x1bb8a8',
         'raw_hex': exec_raw.hex(), 'sha256': hashlib.sha256(exec_raw).hexdigest(),
         'compiled_self_exec_id_offset': actor['s2_task_self_exec_id'],
         'instructions': ['ldr x2,[x21,#0x720]', 'mov x0,x21', 'mov w1,#0',
                          'add x2,x2,#1', 'str x2,[x21,#0x720]'], 'original_instructions_executed': False})
    life_paths = [KERNEL / name for name in ['mm/mmap.c', 'mm/madvise.c', 'mm/memory.c',
                                            'kernel/fork.c', 'fs/proc/generic.c', 'fs/read_write.c']]
    save('lifecycle-source-evidence.json', {
         'source_hashes': {str(p.relative_to(KERNEL)): sha(p) for p in life_paths},
         'mmap_file_reference': 'mmap_region sets vma->vm_file=get_file(file) before calling file mmap',
         'split_reference': '__split_vma gets vm_file and invokes vm_ops.open',
         'teardown': 'remove_vma invokes vm_ops.close before vm_area_free/fput',
         'fork': 'dup_mmap skips VM_DONTCOPY before file reference and vm_ops.open',
         'madvise_dofork': 'VM_IO rejects MADV_DOFORK',
         'remap_error': 'mmap_region unmaps the whole VMA after file mmap error',
         'proc_cmdline_read': 'proc_single_ops uses seq_read_iter, supported by kernel_read',
         'kernel_vma_executed': False})
    ordinary = helpers.ordinary_dependencies(undefined, catalog)
    save('export-class-audit.json', {'all_ordinary': ordinary,
         'symbols': {name: catalog.get(name) for name in undefined},
         'proprietary_osal_imported': False, 'license_or_export_modification': False,
         'rule': 'every dependency remains an ordinary non-namespaced export even without OSAL'})
    assert ordinary, 'GPL-only or unclassified dependency rejected'
    assert 'remap_pfn_range' in undefined and 'mem_section' in undefined
    assert set(preflight_names) <= set(undefined)
    assert not any(name.startswith(('osal_', 'Backup_', 'kallsyms_')) for name in undefined)
    vmalloc_source = KERNEL / 'mm/vmalloc.c'
    vmalloc_text = vmalloc_source.read_text()
    assert 'EXPORT_SYMBOL(vmap);' in vmalloc_text and 'EXPORT_SYMBOL(vunmap);' in vmalloc_text
    assert 'vmap_pages_range(addr, addr + size, pgprot_nx(prot),' in vmalloc_text
    assert 'if (flags & VM_MAP_PUT_PAGES)' in vmalloc_text
    save('lease-native-contract.json', {'vmalloc_source_sha256': sha(vmalloc_source),
         'header_sha256': sha(KERNEL / 'include/linux/vmalloc.h'),
         'vmap': 'void *(struct page **, unsigned int, unsigned long, pgprot_t)',
         'vunmap': 'void(const void *)', 'view_pages': 5, 'flags': 'VM_MAP, without VM_MAP_PUT_PAGES',
         'page_array_borrowed_for_call_only': True, 'backing_pages_remain_reserved_after_vunmap': True,
         'attributes': 'pgprot_writecombine(PAGE_KERNEL): Normal-NC and non-executable',
         'provider_exports': exports,
         'new_ordinary_dependencies': {name: catalog[name] for name in sorted(set(undefined) - set(old_module['undefined']))},
         'claim_self_pin': 'try_module_get before vmap; failures vunmap as needed then module_put',
         'publish': 'retain the existing pin; no second get, no release/drain after publish',
         'kernel_vmap_executed': False, 'native_refcount_executed': False})
    lease_client_checks(run, command, exports, catalog)
    assert {p: sha(PREP / p) for p in guarded} == guarded
    run('module-readelf', ['aarch64-linux-gnu-readelf', '-hW', '-SW', '-p', '.modinfo', '-sW', str(artifact)])
    return {'status': 'host_and_cross_build_passed', 'version': VERSION, 'artifact': {
        'path': str(artifact.relative_to(ROOT)), 'sha256': sha(artifact), 'bytes': artifact.stat().st_size},
        'sources': {str(p.relative_to(ROOT)): sha(p) for p in
                    [*SRC.iterdir(), *sorted((ROOT / 'tests/stream2').glob('*.c'))] if p.is_file()},
        'undefined': undefined, 'new_undefined': sorted(set(undefined) - set(old_module['undefined'])),
        'ordinary_exports': exports, 'all_undefined_ordinary_exports': True, 'vermagic': VERMAGIC,
        'lease_api_version': 1, 'lease_host_verified': True, 'legacy_host_receipt_reused': reusable,
        'selfcheck_sources_preserved': True, 'selfcheck_linked_into_module': False,
        'kernel_vmap_executed': False, 'published_self_pin_guest_verified': False,
        'module_field_bindings': bindings, 'prepared_inputs': guarded,
        'private_prepared_copy_used': True, 'modules_prepare_repeated': False, 'full_kernel_build': False,
        'host_verified': True, 'module_guest_loaded': False, 'original_ap_consumed': False,
        'actual_kernel_mmap_readback': False, 'reservation_tokens_deployed': False,
        'fa0028_fa005d_modified': False, 'DMA': False, 'CP_capidtbl': False,
        'MPR_capture': False, 'full_allocator': False, 'vm_started': False}

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name in ['tmp', 'logs', 'module']:
        (OUT / name).mkdir(exist_ok=True)
    receipt = OUT / 'build-receipt.json'
    if receipt.exists():
        number = len(list(OUT.glob('previous-build-*.json'))) + 1
        shutil.copyfile(receipt, OUT / f'previous-build-{number:03d}.json')
    history_before = inventory(HISTORY)
    snapshot = json.loads((HISTORY / 'snapshot.json').read_text())
    assert {name: history_before[name] for name in snapshot['runtime_files']} == snapshot['runtime_files']
    assert inventory(HISTORY / 'source-v1') == snapshot['sources']
    assert not (HISTORY / 'v1-history').exists()
    selfcheck_before = {name: sha(SRC / name) for name in ['selfcheck.c', 'build-selfcheck.py']}
    before, contract_before, public_before = inventory(SHARED), inventory(CONTRACT), inventory(PUBLIC)
    save('build-receipt.json', {'status': 'in_progress', 'version': VERSION, 'vm_started': False})
    try:
        result = build()
    finally:
        shared_ok, contract_ok = before == inventory(SHARED), contract_before == inventory(CONTRACT)
        originals_ok = all(sha(ROOT / name) == wanted for name, wanted in ORIGINALS.items())
        history_ok = history_before == inventory(HISTORY)
        public_ok = public_before == inventory(PUBLIC)
        selfcheck_ok = all(sha(SRC / name) == value for name, value in selfcheck_before.items())
        save('preservation.json', {'shared_prepared_all_files_and_symlinks_unchanged': shared_ok,
             'contract_all_files_and_symlinks_unchanged': contract_ok, 'originals_unchanged': originals_ok,
             'v1_history_all_files_and_symlinks_unchanged': history_ok,
             'public_contract_all_files_and_symlinks_unchanged': public_ok,
             'selfcheck_sources_unchanged': selfcheck_ok, 'selfcheck_sha256': selfcheck_before,
             'shared_before': before, 'contract_before': contract_before, 'vm_started': False})
        assert shared_ok and contract_ok and originals_ok and history_ok and public_ok and selfcheck_ok, 'read-only input changed'
    result['read_only_inputs_unchanged'] = True
    result['v1_history_unchanged'] = True
    save('build-receipt.json', result)
    print('STREAM2_BUILD_PASS', result['artifact']['sha256'], flush=True)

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
