#!/usr/bin/env python3
"""Build the explicit six-tact service/config together. Host and cross build only; no VM."""
import sys
sys.dont_write_bytecode = True
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[3]
SRC = Path(__file__).resolve().parent
OUT = ROOT / 'runtime/research/input-batch-impl'
SHARED = ROOT / 'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
KERNEL = SHARED.parent / 'official-source/linux-kernel'
PROFILE = 'virtual-six-tact-resident-v1'
VERMAGIC = '5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'
KEYS = (3, 0x15, 0x30, 0x1ab, 0x1ac, 0x1af)
MEDIA_KEYS = (0x0c000003, 0x0c000004)
CONFIG_BYTES = 416
ASSETS = (
    ('runtime/imports/dev/vmlinux.bin', '/system/vmlinux.bin', 'b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3'),
    ('runtime/original-usr/kmod/osal_uipc.ko', '/usr/kmod/osal_uipc.ko', '0fcc08d7043599458a1c59ab850a44950ed7ed215c83ef071ef971293c6765f0'),
    ('runtime/original-usr/lib/libosal_uipc.so', '/usr/lib/libosal_uipc.so', 'a50fbb0540ba093f2df266289aa13a3caec77323887e24eb74f634c42880977d'),
    ('runtime/original-usr/lib/libObj.so', '/usr/lib/libObj.so', '80fd8491ade7d51ee1baa83cfc78f608c53b94c39d22ae316b7c6a1c1c412768'),
    ('runtime/original-usr/lib/appFw.so', '/usr/lib/appFw.so', '23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472'),
    ('runtime/original-usr/lib/libbackup.so', '/usr/lib/libbackup.so', 'e3ad5d5525f695d8d6f5197eb5187374f8467f6a0dcd6718828d1cea2fda6252'),
    ('runtime/original-usr/kmod/backup.ko', '/usr/kmod/backup.ko', '52a73fbf05710e9598e2dfc92438a54b13f1941e30f2bd1f2cddcc1358a34cb0'),
)
OSAL = {'osal_reg_sync_msg_queue_cb', 'osal_stat_msgq', 'osal_msg_size', 'osal_get_msg_src',
        'osal_valloc_msg_wait', 'osal_set_msg_src', 'osal_snd_msg', 'osal_free_msg'}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def sha(path):
    digest = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2) + '\n')


def qid_value(text):
    value = int(text, 0)
    if not (0 <= value <= 0xffffffff and value >> 28 == 8 and value & 0x7fff and
            not value & 0x8000 and value & 0xffff != 0x20 and value != 0xa5a5a5a5):
        raise ValueError('a nonzero local owned QID, distinct from Recv, is required')
    return value


def generate_header(path, qid):
    qid_value(hex(qid))
    text = ('/* One build-selected owned queue for both config and producer. No default. */\n'
            '#ifndef A7M5_VIRTUAL_INPUT_CONFIG_GENERATED_H\n'
            '#define A7M5_VIRTUAL_INPUT_CONFIG_GENERATED_H\n'
            f'#define A7M5_INPUT_STATUS_QID 0x{qid:08x}u\n'
            '#endif\n')
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def environment(out):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('KBUILD_', 'KCONFIG_')) and k not in
           {'ARCH', 'CROSS_COMPILE', 'CC', 'CFLAGS', 'CPPFLAGS', 'LDFLAGS', 'KCFLAGS', 'MAKEFLAGS', 'MFLAGS', 'LLVM', 'LLVM_IAS'}}
    (out / 'tmp').mkdir(parents=True, exist_ok=True)
    env.update(LC_ALL='C', TMPDIR=str(out / 'tmp'), PYTHONDONTWRITEBYTECODE='1')
    return env


def runner(out):
    logs = out / 'logs'
    logs.mkdir(parents=True, exist_ok=True)
    env = environment(out)

    def run(label, command):
        stem = f'{len(list(logs.glob("*.json"))) + 1:03d}-{label}'
        result = subprocess.run([str(x) for x in command], cwd=ROOT, env=env, capture_output=True, text=True, timeout=60)
        (logs / (stem + '.stdout')).write_text(result.stdout)
        (logs / (stem + '.stderr')).write_text(result.stderr)
        save(logs / (stem + '.json'), {'command': [str(x) for x in command], 'rc': result.returncode})
        print(label, result.returncode, flush=True)
        result.check_returncode()
        return result.stdout
    return run


def host_checks(out, qid, run):
    generated = out / 'generated/virtual_input_config_generated.h'
    generate_header(generated, qid)
    results = {}
    for name, flags in [('O2', ['-O2', '-pedantic']),
                        ('asan-ubsan', ['-O2', '-g', '-fsanitize=address,undefined',
                                        '-fno-omit-frame-pointer', '-fno-pie', '-no-pie'])]:
        binary = out / ('host-' + name)
        run(name + '-compile', ['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-pthread', *flags,
                               '-I' + str(generated.parent), SRC / 'core.c', SRC / 'host_test.c',
                               ROOT / 'source/bootstrap/input-config.c', '-o', binary])
        text = run(name + '-test', [binary])
        check(text.startswith('VIRTUAL_INPUT_HOST_PASS '), 'host result marker')
        results[name] = {'result': json.loads(text.split(' ', 1)[1]), 'sha256': sha(binary)}
    blob = out / 'input-config.bin'
    run('config-dump-from-C', [out / 'host-O2', '--dump', blob])
    verify_blob(blob.read_bytes(), qid)
    save(out / 'host-receipt.json', {'status': 'passed', 'runs': results, 'status_qid': qid,
         'generated_header_sha256': sha(generated), 'blob_sha256': sha(blob),
         'native_kernel_executed': False, 'vm_started': False})
    return results


def verify_blob(blob, qid):
    check(len(blob) == CONFIG_BYTES, 'actual blob size')
    check(struct.unpack_from('<4I', blob) == (0, 384, 2, 384), 'type2 record header')
    check(blob[400:] == bytes(16), 'terminator')
    rows = list(struct.iter_unpack('<12I', blob[16:400]))
    for key, row in zip(KEYS + MEDIA_KEYS, rows):
        source = qid if key in KEYS else 0
        flags = 0 if key in KEYS else 0x40
        check(row == (0, 0, key, 0, 0, 0, 0, 0, flags, source, 0, 0), 'input routing row policy')
    return rows


def load_helper():
    path = ROOT / 'source/services/kikilog/build.py'
    receipt = json.loads((ROOT / 'runtime/research/kikilog-build/build-receipt.json').read_text())
    check(sha(path) == receipt['sources'][str(path.relative_to(ROOT))], 'read-only export helper identity')
    spec = importlib.util.spec_from_file_location('virtual_input_export_reader', path)
    helper = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helper)
    return helper, receipt


def osal_exports():
    result = {}
    with (ROOT / ASSETS[1][0]).open('rb') as stream:
        elf = ELFFile(stream)
        symbols = elf.get_section_by_name('.symtab')
        for section_name, kind in [('.rela__ksymtab', 'EXPORT_SYMBOL'), ('.rela__ksymtab_gpl', 'EXPORT_SYMBOL_GPL')]:
            rels = elf.get_section_by_name(section_name)
            if not rels:
                continue
            records = {}
            for rel in rels.iter_relocations():
                records.setdefault(rel['r_offset'] // 12, {})[rel['r_offset'] % 12] = rel
            for index, record in records.items():
                check(set(record) == {0, 4, 8}, 'complete export record')
                target = symbols.get_symbol(record[0]['r_info_sym'])
                values = []
                for offset in (4, 8):
                    rel = record[offset]
                    symbol = symbols.get_symbol(rel['r_info_sym'])
                    raw = elf.get_section(symbol['st_shndx']).data()
                    at = symbol['st_value'] + rel['r_addend']
                    values.append(raw[at:raw.index(b'\0', at)].decode())
                check(values[0] == target.name, 'export string identity')
                result[target.name] = {'kind': kind, 'namespace': values[1], 'provider': 'osal_uipc', 'record': index}
    return result


def original_contract(out):
    fixed = {}
    for relative, guest, digest in ASSETS:
        path = ROOT / relative
        check(sha(path) == digest, 'original content ' + relative)
        fixed[relative] = {'sha256': digest, 'guest_path': guest, 'bytes': path.stat().st_size}
    # Reuse the already collected full getter and binding tables; do not repeat asset searches.
    bindings = json.loads((ROOT / 'runtime/research/input-event-v38/ap-bindings/bindings.json').read_text())
    check(bindings['original_sha256']['appFw.so'] == ASSETS[4][2], 'binding provider identity')
    table_rows = bindings['bindings']
    app_bytes = (ROOT / ASSETS[4][0]).read_bytes()
    for key in KEYS + MEDIA_KEYS:
        matching = [r for r in table_rows if r['physical32'] == key]
        check(len(matching) == 1 and matching[0]['logical32'] == key and
              matching[0]['condition32'] == 0x7ffffffe, 'original physical binding')
        row = matching[0]
        offset = int(row['file_offset'], 16)
        check(app_bytes[offset:offset+12].hex() == row['raw_hex'] == struct.pack('<3I', key, key, 0x7ffffffe).hex(),
              'original physical row bytes')
    reused_path = ROOT / 'runtime/research/input-event-v38/config-contract/consumer-evidence.json'
    reused = json.loads(reused_path.read_text())
    check(reused['sha256'] == ASSETS[3][2], 'getter provider identity')
    obj = (ROOT / ASSETS[3][0]).read_bytes()
    reused_windows = []
    for window in reused['windows']:
        if window['label'] not in ('get-phy-key-status', 'send-queue-message'):
            continue
        offset = window['file_offset']
        raw = bytes.fromhex(window['raw_hex'])
        check(obj[offset:offset+len(raw)] == raw and hashlib.sha256(raw).hexdigest() == window['raw_sha256'],
              'reused getter/helper bytes')
        reused_windows.append({'label': window['label'], 'rva': window['va'], 'sha256': window['raw_sha256']})
    check(len(reused_windows) == 2, 'both reused status functions')
    for address, expected in {0xcf5f8: '0000b012', 0xcf6ec: 'ff4f0829', 0xcf750: 'e04f40b9',
                              0xd55c8: '9a0bfe97', 0xd55d4: '1f16fe97',
                              0xd2160: '422040b9', 0xd2164: 'e2023037'}.items():
        check(obj[address:address+4].hex() == expected, 'original status business-result pin')
    normal = app_bytes[0x3c97370:0x3c97370+1085*12]
    for key in MEDIA_KEYS:
        check(list(struct.iter_unpack('<3I',normal)).count((key,key,0x7ffffffe))==1,
              'native normal1085 table also subscribes to media key')
    pins = []
    # Exact ABI checks are small fixed windows, not another static search.
    for relative, symbol_name, addresses in [
        ('runtime/original-usr/lib/libbackup.so', 'Backup_read', {0x1e78: '62008052', 0x1e80: 'e02740b9'}),
        ('runtime/original-usr/kmod/backup.ko', 'Backup_read', {0x2528: '03008052', 0x2544: 'e003142a'}),
        ('runtime/original-usr/kmod/osal_uipc.ko', 'osal_reg_public', {0x40ec: '403c42f9', 0x40f4: '413c02f9'}),
    ]:
        with (ROOT / relative).open('rb') as stream:
            elf = ELFFile(stream)
            symbols = elf.get_section_by_name('.symtab') or elf.get_section_by_name('.dynsym')
            symbol = next(s for s in symbols.iter_symbols() if s.name == symbol_name and s['st_shndx'] != 'SHN_UNDEF')
            section = elf.get_section(symbol['st_shndx'])
            raw = section.data()
            for address, expected in addresses.items():
                check(raw[address - section['sh_addr']:address - section['sh_addr'] + 4].hex() == expected, 'original ABI pin')
            pins.append({'path': relative, 'symbol': symbol_name, 'rva': symbol['st_value'],
                         'pins': {hex(k): v for k, v in addresses.items()}})
    save(out / 'original-contract.json', {'fixed_assets': fixed, 'pins': pins,
         'reused_status_windows': reused_windows, 'reused_consumer_evidence_sha256': sha(reused_path),
         'Backup_read_success': 'copied byte count; libbackup returns reply slot, not backup_sync_msg transport rc',
         'status_business_result': 'original getter libObj cf750 loads body+0xc; 7fffffff is original unknown',
         'public_registration': 'global singleton CP public table; local status service uses reg_sync only',
         'media_sharing':{'keys':list(MEDIA_KEYS),'flag_field_offset':32,'mask':64,
             'native_guard':'libObj+d2160 LDR flag+20; d2164 TBNZ bit6 skips duplicate-key refusal',
             'consumers':'original MediaDetect and original1085-key UI listener',
             'status_source_provided':False,'Sony_factory_configuration':False},
         'vm_started': False})
    return fixed


def build(out, qid):
    out.mkdir(parents=True, exist_ok=True)
    run = runner(out)
    fixed = original_contract(out)
    helper, previous = load_helper()
    guarded = previous['prepared_inputs']
    before = {p: sha(SHARED / p) for p in guarded}
    check(before == guarded, 'existing prepared input identity')
    sources = [p for p in SRC.iterdir() if p.is_file()]
    sources += [ROOT / 'source/bootstrap/input-config.c', ROOT / 'source/bootstrap/input-config.h', ROOT / 'tests/test_virtual_input.py']
    source_hashes = {str(p.relative_to(ROOT)): sha(p) for p in sources}
    try:
        host = host_checks(out, qid, run)
        generated = out / 'generated'
        for name, flags in [('config', ['-fPIC']), ('core', [])]:
            source = ROOT / 'source/bootstrap/input-config.c' if name == 'config' else SRC / 'core.c'
            run('aarch64-' + name, ['aarch64-linux-gnu-gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                                   *flags, '-I' + str(generated), '-c', source, '-o', out / (name + '.aarch64.o')])
        catalog, _, _ = helper.kernel_export_catalog()
        guest_libc = ROOT / 'runtime/prepared/root/lib/aarch64-linux-gnu'
        key_tool = out / 'a7m5-virtual-key'
        run('aarch64-key-tool', ['clang', '--target=aarch64-linux-gnu', '-std=c11', '-fuse-ld=lld',
            '-nostdlib', '-O2', '-mno-outline-atomics', '-Wall', '-Wextra', '-Werror',
            '-isystem', '/usr/aarch64-linux-gnu/include', '-I' + str(SRC), '-I' + str(generated),
            '-fPIE', '-pie', SRC / 'key.c', SRC / 'key_protocol.c', '-Wl,-e,_start',
            '-Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1', guest_libc / 'libc-2.31.so',
            guest_libc / 'ld-2.31.so', '-Wl,--no-undefined', '-o', key_tool])
        key_info = run('key-tool-readelf', ['readelf', '-hW', '-lW', '-dW', '-VW', key_tool])
        check('AArch64' in key_info and 'GLIBC_PRIVATE' not in key_info, 'key tool guest ABI')
        native_exports = osal_exports()
        check(OSAL <= native_exports.keys() and helper.ordinary_dependencies(OSAL, native_exports), 'ordinary OSAL ABI')
        catalog.update(native_exports)
        prep = out / 'kernel-build'
        if not prep.exists():
            shutil.copytree(SHARED, prep, symlinks=True)
        check({p: sha(prep / p) for p in guarded} == guarded, 'private prepared inputs')
        module = out / 'module'
        module.mkdir(exist_ok=True)
        for source in SRC.iterdir():
            if source.suffix in ('.c', '.h') and source.name != 'host_test.c' or source.name == 'Makefile':
                destination = module / source.name
                if not destination.exists() or destination.read_bytes() != source.read_bytes():
                    shutil.copyfile(source, destination)
        header = generated / 'virtual_input_config_generated.h'
        shutil.copyfile(header, module / header.name)
        asset_text = ['/* Generated from fixed originals. No hash override parameters. */',
                      'struct vp_asset { const char *path; u64 bytes; u8 digest[32]; };',
                      'static const struct vp_asset vp_assets[]={']
        for relative, guest, digest in ASSETS:
            values = ','.join('0x' + digest[i:i+2] for i in range(0, 64, 2))
            asset_text.append('    {"' + guest + '",' + str(fixed[relative]['bytes']) + 'ULL,{' + values + '}},')
        asset_text.append('};')
        (module / 'assets_generated.h').write_text('\n'.join(asset_text) + '\n')
        extra = out / 'osal_uipc.symvers'
        extra.write_text(''.join('0x00000000\t' + name + '\tosal_uipc\tEXPORT_SYMBOL\t\n' for name in sorted(OSAL)))
        run('external-module', ['make', '-C', KERNEL, 'O=' + str(prep), 'ARCH=arm64',
                                'CROSS_COMPILE=aarch64-linux-gnu-', 'M=' + str(module),
                                'KBUILD_EXTRA_SYMBOLS=' + str(extra), '-j4', 'modules', 'actor_abi_probe.o'])
        actor = helper.object_constants(module / 'actor_abi_probe.o')
        check(actor['vp_module_size'] == json.loads((ROOT / 'runtime/research/kikilog-build/actor-abi.json').read_text())['compiled_offsets']['kl_module_size'], 'original struct module size')
        for name, expected in {'vp_task_tgid': 0x444, 'vp_task_canary': 0x448, 'vp_public_size': 16,
                               'vp_public_sync': 8, 'vp_edge_size': 16, 'vp_status_size': 24,
                               'vp_snapshot_size': 224, 'vp_unknown': 0x7fffffff}.items():
            check(actor[name] == expected, name)
        save(out / 'actor-abi.json', {'compiled_offsets': actor, 'permanent_reader_task_refs_maximum': 1, 'native_executed': False})
        artifact = module / 'a7m5_virtual_input.ko'
        with artifact.open('rb') as stream:
            elf = ELFFile(stream)
            check(elf['e_machine'] == 'EM_AARCH64' and elf['e_type'] == 'ET_REL', 'native module ELF')
            metadata = elf.get_section_by_name('.modinfo').data().split(b'\0')
            check(b'license=GPL' in metadata and b'version=1' in metadata and b'depends=osal_uipc' in metadata, 'unchanged license/dependency')
            check(('vermagic=' + VERMAGIC).encode() in metadata and not elf.get_section_by_name('__versions'), 'original vermagic/no versions')
            symbols = list(elf.get_section_by_name('.symtab').iter_symbols())
            undefined = sorted({s.name for s in symbols if s.name and s['st_shndx'] == 'SHN_UNDEF'})
            check('cleanup_module' not in {s.name for s in symbols}, 'unload forbidden')
            check(not any('unreg' in n for n in undefined), 'no unsafe unregister')
            check(elf.get_section_by_name('.gnu.linkonce.this_module')['sh_size'] == actor['vp_module_size'], 'module ABI')
        ordinary = helper.ordinary_dependencies(undefined, catalog)
        save(out / 'export-audit.json', {'all_ordinary': ordinary, 'symbols': {n: catalog.get(n) for n in undefined},
             'inherited_proprietary_taint_expected': True, 'license_export_bypass': False})
        check(ordinary, 'unknown or GPL-only undefined symbol')
        run('module-readelf', ['readelf', '-hW', '-SW', '-p', '.modinfo', '-sW', artifact])
        check(source_hashes == {p: sha(ROOT / p) for p in source_hashes}, 'source changed during build')
        result = {'status': 'host_and_cross_build_passed', 'profile': PROFILE, 'status_qid': qid,
                  'artifact': {'path': str(artifact.relative_to(ROOT)), 'sha256': sha(artifact), 'bytes': artifact.stat().st_size},
                  'config_blob': {'path': str((out / 'input-config.bin').relative_to(ROOT)), 'bytes': CONFIG_BYTES, 'sha256': sha(out / 'input-config.bin')}, 
                  'generated_header': {'path': str(header.relative_to(ROOT)), 'sha256': sha(header)},
                  'config_object_sha256': sha(out / 'config.aarch64.o'), 'sources': source_hashes,
                  'key_tool': {'path': str(key_tool.relative_to(ROOT)), 'sha256': sha(key_tool),
                               'bytes': key_tool.stat().st_size, 'guest_execution': False},
                  'fixed_assets': fixed, 'prepared_inputs': guarded, 'host': host, 'undefined': undefined,
                  'all_undefined_ordinary_exports': ordinary, 'vermagic': VERMAGIC,
                  'module_loaded': False, 'native_callback_executed': False, 'native_queue_consumed': False,
                  'original_ctor_threads_verified': False, 'original_AP_consumed': False,
                  'original_28B_32B_consumption_verified': False, 'receiver_thread_generation_pin_verified': False,
                  'receiver_lifetime_policy': 'explicit ready activation, one resident AP/Recv per VM; actual AP task retained, no restart or unregister',
                  'Sony_factory_configuration': False, 'type7_implemented': False, 'complete_Backup': False,
                  'vm_started': False}
        save(out / 'build-receipt.json', result)
        return result
    finally:
        unchanged = {p: sha(SHARED / p) for p in guarded} == before
        original_unchanged = all(sha(ROOT / p) == x['sha256'] for p, x in fixed.items())
        save(out / 'preservation.json', {'shared_prepared_inputs_unchanged': unchanged,
             'original_assets_unchanged': original_unchanged, 'vm_started': False})
        check(unchanged and original_unchanged, 'read-only inputs changed')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--status-qid', required=True, type=qid_value, help='explicit free local status QID, no default')
    args = parser.parse_args()
    try:
        result = build(OUT, args.status_qid)
    except Exception as exc:
        OUT.mkdir(parents=True, exist_ok=True)
        save(OUT / f'failure-{len(list(OUT.glob("failure-*.json")))+1:03d}.json', {'error': repr(exc), 'vm_started': False})
        save(OUT / 'build-receipt.json', {'status': 'failed', 'error': repr(exc), 'vm_started': False})
        raise
    print('VIRTUAL_INPUT_BUILD_PASS', result['artifact']['sha256'])


if __name__ == '__main__':
    main()
