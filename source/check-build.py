#!/usr/bin/env python3
"""Check build identity and query help only; never create or run a guest."""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
QEMU = ROOT / 'runtime/qemu/build/qemu-system-aarch64'
DTC = ROOT / 'runtime/tools/dtc'


def output(*command):
    return subprocess.check_output(command, text=True, stderr=subprocess.STDOUT)


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    version = output(str(QEMU), '--version')
    assert 'QEMU emulator version 11.1.2' in version, version
    help_text = output(str(QEMU), '-machine', 'virt,help')
    assert 'a7m5=<bool>' in help_text, help_text
    assert 'RAM base 0x200000000' in help_text, help_text
    assert 'UART0 alias 0xfc592000' in help_text, help_text
    assert 'CXD90201 four-channel hwtimer, 16MHz counter 0xf4100000' in help_text, help_text
    assert 'narrow timer/UART SCU reset and same-GIC alias' in help_text, help_text
    assert 'gic-version=' in help_text, help_text
    loader_help = output(str(QEMU), '-device', 'loader,help')
    for option in ('addr=', 'file=', 'cpu-num=', 'force-raw='):
        assert option in loader_help, loader_help
    dtc_version = output(str(DTC), '--version').strip()
    with tempfile.TemporaryDirectory(prefix='dtc-check-', dir=ROOT / 'runtime/qemu') as tmp:
        source = Path(tmp) / 'check.dts'
        binary = Path(tmp) / 'check.dtb'
        source.write_text('/dts-v1/; / { #address-cells = <2>; #size-cells = <2>; '
                          'memory@200000000 { device_type = "memory"; reg = <2 0 1 0>; }; };\n')
        subprocess.run([str(DTC), '-I', 'dts', '-O', 'dtb', '-o', str(binary), str(source)], check=True)
        decoded = output(str(DTC), '-I', 'dtb', '-O', 'dts', str(binary))
        assert 'memory@200000000' in decoded, decoded
        assert 'reg = <0x02 0x00 0x01 0x00>;' in decoded, decoded
    manifest = json.loads((ROOT / 'source/manifest.json').read_text())
    if sha256(ROOT / 'source/qemu-a7m5.patch') != manifest['patch_sha256']:
        raise SystemExit('Cumulative patch differs from manifest')
    patched_source = {}
    for name, record in manifest['patched_files'].items():
        actual = sha256(ROOT / 'runtime/qemu/qemu-11.1.2' / name)
        if actual != record['after']:
            raise SystemExit('Patched source differs from manifest: ' + name)
        patched_source[name] = actual
    receipt = {
        'qemu_version': version.splitlines()[0],
        'dtc_version': dtc_version,
        'archive_sha256': manifest['archive_sha256'],
        'patch_sha256': manifest['patch_sha256'],
        'patched_source_sha256': patched_source,
        'official_uart_source_pins': manifest['official_uart_source_pins'],
        'official_timer_source_pins': manifest['official_timer_source_pins'],
        'qemu_binary': str(QEMU.relative_to(ROOT)),
        'qemu_sha256': sha256(QEMU),
        'dtc_binary': str(DTC.relative_to(ROOT)),
        'dtc_sha256': sha256(DTC),
        'machine': 'virt,a7m5=on,secure=off,gic-version=3,acpi=off',
        'cpu': 'cortex-a53',
        'recommended_memory': '4G',
        'ram_base': '0x200000000',
        'uart0': {'base': '0x09000000', 'spi': 1, 'intid': 33,
                  'regshift': 2, 'reg_io_width': 4, 'clock_hz': 24000000,
                  'early_debug_alias': '0xfc592000', 'alias_size_bytes': 32,
                  'alias_target': 'same-uart0-register-region', 'separate_chardev': False,
                  'alias_guest_consumption_verified': False,
                  'capability_probes': [{'base': '0x090000f4', 'size_bytes': 8},
                                         {'base': '0x090003d0', 'size_bytes': 4}],
                  'capability_probe_value': 0, 'capability_probes_read_only': True},
        'uart_reset_controller': {'compatible': 'scu,lin-reset', 'base': '0xfc5e1400',
                                  'size_bytes': 768, 'supported_ids': [4, 5],
                                  'supported_bits': [8, 9], 'initial_state': 768,
                                  'read_offsets': ['0x40', '0x44', '0x48'],
                                  'w1s_offset': '0x44', 'w1c_offset': '0x48',
                                  'active_low': True, 'assert_action': 'device_cold_reset-uart0',
                                  'unknown_access': 'MEMTX_ERROR-and-guest-error',
                                  'original_driver_consumption_verified': False},
        'entry_register_window': {'base': '0xf4100000', 'size_bytes': 4096,
                                  'backing': 'cxd90201-counter-mmio',
                                  'expected_entry_writes': [{'offset': '0x20', 'value': 16000000},
                                                            {'offset': '0x0', 'value': 1}],
                                  'guest_write_readback_verified': False,
                                  'timer_functionality': True, 'irq_functionality': False,
                                  'counter_hz': 16000000, 'count_low': '0x8', 'count_high': '0xc'},
        'hwtimer': {'base': '0xf1a20000', 'channels': 4, 'stride_bytes': 4096,
                    'counter_hz': 1000000, 'intids': [104, 105, 106, 107],
                    'mode': 'original-free-run-absolute-compare',
                    'control_values': [50, 4146, 4402], 'clear_mask': 17,
                    'clock_bank': '0xfc5e10a0', 'clock_mask': 255,
                    'reset_bank': '0xfc5e14a0', 'reset_mask': 85,
                    'unknown_access': 'MEMTX_ERROR-and-guest-error',
                    'load_oneshot_periodic': 'unsupported-without-consumer-evidence',
                    'guest_consumption_verified': False, 'migration_supported': False},
        'architected_counter_hz': 16000000,
        'gic_original_alias': {'base': '0xf4400000', 'target': '0x08000000',
                               'size_bytes': 65536, 'same_distributor_region': True,
                               'gicr_alias_required_by_observed_hwtimer': False},
        'host_checks_passed': ['qemu-version', 'machine-property-help', 'entry-mapping-profile-help',
                               'generic-loader-options', 'dtc-high-address-roundtrip'],
        'vm_started_by_build_or_check': False,
        'guest_boot_verified': False,
        'limited_uart_functional_model': True,
        'limited_cxd90201_timer_model': True,
        'sony_asic_emulation': False,
    }
    (ROOT / 'runtime/qemu/build-receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print('QEMU_AND_DTC_HOST_CHECKS_PASS')


if __name__ == '__main__':
    main()
