#!/usr/bin/env python3
"""Build the small guest-only bootstrap against the supplied original glibc."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from boot_model_profile import write_boot_model_profile
from a7m5_assets import PREPARED, digest, verify_prepared
from a7m5_vm import (LCD_RANGE, FUNCTIONAL_DMM_RANGE, FUNCTIONAL_DMM_TOKEN,
                      VIRTUAL_GPE_RAM_RANGE, VIRTUAL_GPE_RAM_TOKEN,UI_CACHE_RANGE,UI_CACHE_TOKEN,
                      cache_reservation,
                      MP_RESOURCE_ADDR, MP_RESOURCE_BYTES, MP_RESOURCE_SHA256, MP_RESOURCE_TOKEN,
                      REMOTE_BOARD_ADDR, REMOTE_BOARD_BYTES,
                      MPR_BACKING_RANGES, MPR_LOGICAL_WINDOW, MPR_RESOURCE_VALUES,
                      app_reservations, lcd_reservation, mpr_reservations)


def main():
    verify_prepared()
    input_out = ROOT / 'runtime/research/input-batch-impl'
    input_generated = input_out / 'generated/virtual_input_config_generated.h'
    if not input_generated.is_file():
        subprocess.run([sys.executable, str(ROOT / 'source/services/virtual-input/build.py'),
                        '--status-qid', '0x807a0060'], check=True)
    input_receipt = json.loads((input_out / 'build-receipt.json').read_text())
    if input_receipt.get('status_qid') != 0x807a0060 or input_receipt.get('config_blob', {}).get('bytes') != 416:
        raise ValueError('input config/module identity is not the six-key plus native-media routing profile')
    if input_receipt['config_blob']['sha256'] != digest(input_out / 'input-config.bin'):
        raise ValueError('virtual input config receipt and actual blob differ')
    out = ROOT / 'runtime/research/bootstrap'
    out.mkdir(parents=True, exist_ok=True)
    setup_out = ROOT / 'runtime/research/ui-setup-native-impl'
    subprocess.run([sys.executable, '-B', str(ROOT / 'source/services/ui-setup/build.py')], check=True)
    setup_receipt = json.loads((setup_out / 'build-receipt.json').read_text())
    if (setup_receipt.get('status') != 'host_and_cross_build_passed' or
        setup_receipt.get('profile') != 'ui-setup-functional-v1' or
        setup_receipt.get('clock') != 'virtual-clock-v1' or
        not setup_receipt.get('all_undefined_ordinary_exports')):
        raise ValueError('native UI setup build/ordinary export guard failed')
    for source, expected in {**setup_receipt['sources'], **setup_receipt['generated_inputs']}.items():
        if digest(ROOT / source) != expected:
            raise ValueError('native UI setup source/generated receipt differs: ' + source)
    if digest(ROOT / setup_receipt['artifact']['path']) != setup_receipt['artifact']['sha256']:
        raise ValueError('native UI setup module receipt differs')
    boot_model_profile = write_boot_model_profile(out)
    kemco = PREPARED / 'originals/p1/boot/kemco.txt'
    tokens = app_reservations(kemco.read_text(), (PREPARED / 'root.cpio').stat().st_size)
    tokens.append(FUNCTIONAL_DMM_TOKEN)
    tokens.append(cache_reservation(tokens,(PREPARED/'root.cpio').stat().st_size))
    tokens.append(MP_RESOURCE_TOKEN)
    if digest(PREPARED / 'root/system/mpImages.dat') != MP_RESOURCE_SHA256:
        raise ValueError('original M5 MP resource identity mismatch')
    ranges = []
    for token in tokens:
        match = re.fullmatch(r'memrsv=(0x[0-9a-fA-F]+)@(0x[0-9a-fA-F]+)(?::(?:uc|ex))?', token)
        size, begin = (int(part, 16) for part in match.groups())
        ranges.append((begin, begin + size))
    ranges.append(VIRTUAL_GPE_RAM_RANGE)
    ranges.sort()
    if len(ranges) > 32 or any(a[1] > b[0] for a, b in zip(ranges, ranges[1:])):
        raise ValueError('ambiguous original UI reservations')
    header = out / 'ui-profile-generated.h'
    token = lcd_reservation(tokens, (PREPARED / 'root.cpio').stat().st_size)
    mpr_tokens = mpr_reservations(tokens + [token], (PREPARED / 'root.cpio').stat().st_size)
    header.write_text('/* Generated from the same original reservations as this guest. */\n'
                      '#define UI_LCD_TOKEN "' + token + '"\n'
                      '#define UI_DMM_TOKEN "' + FUNCTIONAL_DMM_TOKEN + '"\n'
                      '#define UI_GPE_RAM_TOKEN "' + VIRTUAL_GPE_RAM_TOKEN + '"\n'
                      '#define UI_CACHE_TOKEN "' + UI_CACHE_TOKEN + '"\n'
                      '#define UI_CACHE_BEGIN %#xULL\n' % UI_CACHE_RANGE[0] +
                      '#define UI_CACHE_BYTES %#xULL\n' % (UI_CACHE_RANGE[1]-UI_CACHE_RANGE[0]) +
                      '#define UI_MP_TOKEN "' + MP_RESOURCE_TOKEN + '"\n'
                      '#define UI_MP_BEGIN %#xULL\n' % MP_RESOURCE_ADDR +
                      '#define UI_MP_BYTES %#xUL\n' % MP_RESOURCE_BYTES +
                      '#define UI_BOARD_BEGIN %#xULL\n' % REMOTE_BOARD_ADDR +
                      '#define UI_BOARD_BYTES %#xULL\n' % REMOTE_BOARD_BYTES +
                      'static const char *const ui_mpr_tokens[] = {' +
                      ','.join(json.dumps(t) for t in mpr_tokens) + '};\n' +
                      'static const struct { uint32_t id; uint64_t value; } ui_mpr_resources[] = {\n' +
                      ''.join('    {%#xU,%#xULL},\n' % (key, value) for key, value in MPR_RESOURCE_VALUES.items()) + '};\n' +
                      'static const unsigned char ui_mp_sha256[32] = {' +
                      ','.join('0x' + MP_RESOURCE_SHA256[i:i+2] for i in range(0,64,2)) + '};\n' +
                      'static const struct a7m5_ui_range ui_lcd = {%#xULL,%#xULL};\n' % LCD_RANGE +
                      'static const struct a7m5_ui_range ui_ram[] = {{0x200000000ULL,0x300000000ULL},'
                      '{%#xULL,%#xULL}};\n' % VIRTUAL_GPE_RAM_RANGE +
                      'static const struct a7m5_ui_range ui_dmm[] = {\n' +
                      ''.join('    {%#xULL,%#xULL},\n' % pair for pair in ranges) + '};\n')
    libc = PREPARED / 'root/lib/aarch64-linux-gnu'
    common = ['clang', '--target=aarch64-linux-gnu', '-std=c11', '-fuse-ld=lld', '-nostdlib',
              '-O2', '-mno-outline-atomics', '-Wall', '-Wextra', '-Werror',
              '-isystem', '/usr/aarch64-linux-gnu/include']
    libraries = [str(libc / name) for name in ['libc-2.31.so', 'libdl-2.31.so', 'ld-2.31.so']]
    targets = {
        'libm5-monitor-memory.so': ['source/bootstrap/mwf-memory.c', 'source/ui/sha256.c',
                                   'source/bootstrap/ui-install.c', 'source/bootstrap/input-config.c',
                                   'source/bootstrap/ui-setup.c', 'source/services/ui-setup/monitor.c'],
        'libm5-ipc-observe.so': ['source/bootstrap/ipc-observe.c'],
        'libm5-bt-log-guard.so': ['source/bootstrap/bt-log-guard.c'],
        'libm5-queue-observe.so': ['source/bootstrap/queue-observe.c'],
        'libm5-boot-observe.so': ['source/bootstrap/boot-observe.c'],
        'libm5-abort-trace.so': ['source/bootstrap/abort-trace.c'],
        'libm5-thread-trace.so': ['source/bootstrap/thread-trace.c'],
        'libm5-dlopen-trace.so': ['source/bootstrap/dlopen-trace.c'],
        'libm5-osal-trace.so': ['source/bootstrap/osal-trace.c'],
        'libm5-msg-observe.so': ['source/bootstrap/msg-observe.c'],
    }
    original_imdb = PREPARED / 'root/usr/lib/libIMDB.so'
    raw = original_imdb.read_bytes()
    if hashlib.sha256(raw).hexdigest() != 'ac6e3883166425a85e27e19d2b8675f2f298c713b785d98fb524588985449aeb':
        raise ValueError('original M5 IMDB identity mismatch')
    patched = bytearray(raw)
    changes = []
    import struct
    for service, offset, expected in [('infra_indctr_init', 0xf7a8, 0xffffff9f),
                                      ('infra_tp_init', 0xf7f0, 0xffffff9f)]:
        old = struct.unpack_from('<I', raw, offset)[0]
        if old != expected:
            raise ValueError('original M5 hardware target mask differs')
        struct.pack_into('<I', patched, offset, old & ~2)
        changes.append({'service': service, 'file_offset': offset, 'old': old, 'new': old & ~2})
    if [i for i, (a, b) in enumerate(zip(raw, patched)) if a != b] != [0xf7a8, 0xf7f0]:
        raise ValueError('unexpected IMDB modification range')
    image = out / 'libIMDB-ui.so'
    image.write_bytes(patched)
    result = {'kemco_sha256': digest(kemco), 'dmm_ranges': ranges, 'lcd_range': LCD_RANGE,
              'functional_dmm_range': FUNCTIONAL_DMM_RANGE,
              'UI_cache_RAM': {'range':UI_CACHE_RANGE,'token':UI_CACHE_TOKEN,'profile':'virtual-ui-cache16-v1',
                               'properties':['0xfa0191','0xfa0192'],'not_Sony_data':True,
                               'original_arena_table_modified':False,'native_consumed':False},
              'virtual_gpe_ram': {'range': VIRTUAL_GPE_RAM_RANGE, 'token': VIRTUAL_GPE_RAM_TOKEN,
                                  'not_Sony_data': True, 'guest_consumed': False},
              'mp_resource': {'physical': MP_RESOURCE_ADDR, 'bytes': MP_RESOURCE_BYTES, 'sha256': MP_RESOURCE_SHA256},
              'remote_board_resource': {'physical': REMOTE_BOARD_ADDR, 'bytes': REMOTE_BOARD_BYTES},
              'mpr_memory': {'backing_ranges': MPR_BACKING_RANGES, 'logical_window': MPR_LOGICAL_WINDOW,
                             'tokens': mpr_tokens, 'resource_values': MPR_RESOURCE_VALUES},
              'boot_model_profile': boot_model_profile,
              'input_config': {'profile': input_receipt['profile'], 'status_qid': input_receipt['status_qid'],
                               'generated_sha256': digest(input_generated),
                               'blob_sha256': digest(input_out / 'input-config.bin')},
              'ui_setup': {'profile': setup_receipt['profile'], 'clock': setup_receipt['clock'],
                           'module': setup_receipt['artifact'], 'generated_inputs': setup_receipt['generated_inputs'],
                           'receipt_sha256': digest(setup_out / 'build-receipt.json'),
                           'source_receipt': setup_receipt['sources'],
                           'native_module_loaded': False, 'vm_started': False},
              'boot_observer_pthread_sha256': digest(libc / 'libpthread-2.31.so'),
              'lcd_token': token, 'imdb_ui_profile': {'original_sha256': digest(original_imdb),
              'sha256': digest(image), 'changes': changes}, 'artifacts': {}, 'commands': []}
    for name, inputs in targets.items():
        target_libraries = libraries + ([str(libc / 'libpthread-2.31.so')] if name == 'libm5-boot-observe.so' else [])
        command = common + ['-shared', '-fPIC', '-I' + str(out), '-I' + str(input_out / 'generated')] + [str(ROOT / p) for p in inputs] + target_libraries + ['-o', str(out / name)]
        result['commands'].append(command)
        subprocess.run(command, check=True)
        source_hashes = {p: digest(ROOT / p) for p in inputs}
        if name in {'libm5-monitor-memory.so','libm5-boot-observe.so'}:
            source_hashes.update({p: digest(ROOT / p) for p in [
                'source/bootstrap/ui-setup.h', 'source/services/ui-setup/abi.h',
                'source/services/ui-setup/monitor.h']})
        result['artifacts'][name] = {'sha256': digest(out / name), 'sources': source_hashes}
    result['profile_sha256'] = digest(header)
    result['glibc_inputs'] = {Path(p).name: digest(p) for p in libraries}
    (out / 'build.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result['artifacts'], indent=2))


if __name__ == '__main__':
    main()
