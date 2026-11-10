"""Offline MP source-slice checks: actual memfd and queue consumer, no VM."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'source/services/mp-model-sync'
OUT = ROOT / 'runtime/research/mp-model-sync-impl'


class MpModelSyncTests(unittest.TestCase):
    def test_actual_memfd_and_queue_o2_and_sanitizers(self):
        OUT.mkdir(parents=True, exist_ok=True)
        receipt = {'vm_started': False, 'original_AP_consumption': False,
                   'native_OSAL_consumption': False, 'mocks_count_as_native': False,
                   'domain_payloads_in_full_snapshot_are_synthetic': True, 'runs': []}
        for name, flags in [('o2', ['-O2', '-fstrict-aliasing']),
                            ('asan-ubsan', ['-O1', '-g', '-fno-omit-frame-pointer',
                                            '-fsanitize=address,undefined', '-fno-pie', '-no-pie'])]:
            with self.subTest(name=name), tempfile.TemporaryDirectory(prefix=name + '-', dir=OUT) as d:
                binary = Path(d) / 'selfcheck'
                cmd = [shutil.which('cc') or 'cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                       '-pthread', '-I' + str(SRC), *flags, str(SRC / 'core.c'),
                       str(SRC / 'no_frame.c'), str(SRC / 'selfcheck.c'), '-o', str(binary)]
                compiled = subprocess.run(cmd, text=True, capture_output=True, timeout=60)
                (OUT / (name + '-compile.log')).write_text(compiled.stdout + compiled.stderr)
                self.assertEqual(compiled.returncode, 0, compiled.stderr)
                env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
                           UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
                run = subprocess.run([str(binary)], text=True, capture_output=True, env=env, timeout=45)
                (OUT / (name + '-selfcheck.log')).write_text(run.stdout + run.stderr)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                result = json.loads(run.stdout)
                self.assertGreater(result['checks'], 4000)
                self.assertEqual(result['queue_consumed'], 769)
                self.assertFalse(result['published'])
                self.assertFalse(result['native_OSAL'])
                receipt['runs'].append({'configuration': name, 'compiler_command': cmd,
                                        'returncode': run.returncode, 'result': result})
        receipt['source_sha256'] = {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                                     for p in SRC.glob('*') if p.suffix in ('.c', '.h')}
        (OUT / 'host-validation.json').write_text(json.dumps(receipt, indent=2) + '\n')

    def test_aarch64_ordinary_adapter_imports(self):
        cc = shutil.which('aarch64-linux-gnu-gcc')
        nm = shutil.which('aarch64-linux-gnu-nm')
        self.assertIsNotNone(cc, 'AArch64 compiler required for original ABI review')
        self.assertIsNotNone(nm)
        with tempfile.TemporaryDirectory(prefix='aarch64-', dir=OUT) as d:
            objects = []
            logs = []
            for name in ('core', 'native_adapter'):
                out = Path(d) / (name + '.o')
                cmd = [cc, '-std=c11', '-O2', '-fstrict-aliasing', '-Wall', '-Wextra',
                       '-Werror', '-ffreestanding', '-fno-builtin', '-I' + str(SRC),
                       '-c', str(SRC / (name + '.c')), '-o', str(out)]
                run = subprocess.run(cmd, text=True, capture_output=True, timeout=60)
                logs.append(' '.join(cmd) + '\n' + run.stdout + run.stderr)
                self.assertEqual(run.returncode, 0, run.stderr)
                objects.append(out)
            linked = Path(d) / 'combined.o'
            subprocess.run([cc, '-r', *map(str, objects), '-o', str(linked)], check=True, timeout=30)
            symbols = subprocess.run([nm, '-u', str(linked)], text=True, capture_output=True, check=True).stdout
            logs.append(symbols)
            self.assertEqual({line.split()[-1] for line in symbols.splitlines()},
                             {'memcpy', 'memset', 'memcmp', 'osal_get_msg_src', 'osal_msg_size'})
            (OUT / 'aarch64-compile.log').write_text('\n'.join(logs))
            all_symbols = subprocess.run([nm, '--defined-only', str(linked)], text=True,
                                         capture_output=True, check=True).stdout
            for name in ('a7m5_mp_model_sync_send', 'a7m5_mp_model_sync_sync_send',
                         'mps_encode_snapshot', 'mps_update_from_source'):
                self.assertIn(' T ' + name, all_symbols)
            self.assertNotIn('osal_reg_public', symbols)
            self.assertNotIn('osal_free_msg', symbols)
            self.assertNotIn('osal_snd_msg', symbols)
            adapter = (SRC / 'native_adapter.c').read_text()
            self.assertNotIn('EXPORT_SYMBOL', adapter)
            self.assertNotIn('module_init', adapter)

    def test_no_frame_original_draw_and_retirement_pins(self):
        directory = ROOT / 'runtime/research/mp-ap-producer-footprints'
        original = (ROOT / 'runtime/original-usr/lib/libMpApp.so').read_bytes()
        self.assertEqual(hashlib.sha256(original).hexdigest(),
                         '7842f8f20e837bd3ac3cb8bac10b0ce20678b74dcff60c828a6e2f98c1f39ea1')
        for name in ('focusmap_fields', 'focusmap_draw_guard', 'focusmap_retirement'):
            row = json.loads((directory / (name + '.json')).read_text())
            raw = bytes.fromhex(row['raw'])
            at = int(row['offset'], 0)
            self.assertEqual(original[at:at + len(raw)], raw)
            self.assertEqual(hashlib.sha256(raw).hexdigest(), row['sha256'])
        # CMN W0,#1 and CMN W1,#1 test exactly FFFFFFFF before resource calls.
        for at in (0x3de44, 0x1fe58):
            self.assertEqual(original[at:at + 4], bytes.fromhex('1f040031'))
        self.assertEqual(original[0x1fe88:0x1fe8c], bytes.fromhex('3f040031'))

    def test_original_utimer_query_contract(self):
        run = subprocess.run(['python3', str(OUT / 'collect_utimer.py')], text=True,
                             capture_output=True, env=dict(os.environ, PYTHONDONTWRITEBYTECODE='1'), timeout=30)
        (OUT / 'utimer-verification.log').write_text(run.stdout + run.stderr)
        self.assertEqual(run.returncode, 0, run.stderr)
        contract = json.loads((OUT / 'utimer-contract.json').read_text())
        self.assertTrue(contract['first_word_is_length_not_opcode'])
        self.assertEqual(contract['callback_bytes'], 16)
        self.assertEqual(contract['status_offset_envelope'], 20)
        self.assertEqual(contract['value_offset_envelope'], 24)
        self.assertFalse(contract['new_timer_implemented'])

    def test_fixed_original_inventory_pins(self):
        spec = importlib.util.spec_from_file_location('mp_model_collect', OUT / 'collect_evidence.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        run = subprocess.run(['python3', str(OUT / 'collect_evidence.py')], text=True,
                             capture_output=True, env=dict(os.environ, PYTHONDONTWRITEBYTECODE='1'), timeout=60)
        (OUT / 'source-verification.log').write_text(run.stdout + run.stderr)
        self.assertEqual(run.returncode, 0, run.stderr)
        inventory = json.loads((OUT / 'inventory.json').read_text())
        self.assertEqual([row['id'] for row in inventory['primary_inventory']],
                         [2,3,4,5,7,8,9,10,11,12,13,14])
        self.assertEqual(inventory['source_only_absent_ids'], [0,1,6])
        self.assertEqual(inventory['full_snapshot_bytes'], 1231)
        self.assertFalse(inventory['native_AP_consumption'])
        # Every retained byte window, including prior failed ISA exploration, stays original.
        for path in OUT.glob('*.json'):
            value = json.loads(path.read_text())
            if not all(k in value for k in ('asset','start','end','raw','sha256')):
                continue
            key = 'cp' if value['asset'].endswith('.bin') else 'mp'
            _, raw = module.x.bounded.read(key, int(value['start'], 0),
                                           int(value['end'], 0)-int(value['start'], 0))
            self.assertEqual(raw.hex(), value['raw'], path.name)
            self.assertEqual(hashlib.sha256(raw).hexdigest(), value['sha256'], path.name)


if __name__ == '__main__':
    unittest.main()
