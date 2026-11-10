"""Offline display provider checks; no VM, physical disk, or other source edits."""
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
SRC=ROOT/'source/services/display-control'
spec=importlib.util.spec_from_file_location('display_control_build_tests',SRC/'build.py')
build=importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


class DisplayControlTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        (ROOT/'runtime/research/display-control-impl').mkdir(parents=True,exist_ok=True)

    def test_O2_and_sanitized_transaction_core(self):
        with tempfile.TemporaryDirectory(dir=ROOT/'runtime/research/display-control-impl') as directory:
            out=Path(directory)
            result=build.host_checks(out,build.runner(out))
            for row in result.values():
                self.assertEqual(row['result']['commands'],60)
                self.assertGreater(row['result']['transactions'],800)
                self.assertFalse(row['result']['native'])
            oracle_spec=importlib.util.spec_from_file_location('display_layout_oracle',ROOT/'runtime/research/display-0144/typed_layout.py')
            oracle=importlib.util.module_from_spec(oracle_spec)
            oracle_spec.loader.exec_module(oracle)
            for label in result:
                fixture=json.loads(subprocess.run([str(out/('host-'+label)),'--layout-fixture'],
                                                  check=True,capture_output=True,text=True).stdout)
                request=bytes.fromhex(fixture['request'])
                actual=bytes.fromhex(fixture['bank'])
                expected,diagnostics=oracle.convert_request(request)
                expected,validation=oracle.lower_validate(expected,0)
                self.assertEqual(validation['result'],0)
                self.assertTrue(diagnostics)  # These log-only enums must retain their full bytes.
                self.assertEqual(actual,expected)
                self.assertEqual(oracle.readback(actual),oracle.readback(expected))
                self.assertEqual((fixture['bytes'],fixture['records']),(768,24))
                self.assertFalse(fixture['native'])

    def test_retained_finite_configuration_records(self):
        contract=json.loads((ROOT/'runtime/research/display-layout-0148/compact-contract.json').read_text())
        slope=bytes.fromhex(contract['013a']['request_hex'])
        layout=bytes.fromhex(contract['observed0148']['raw40'])
        self.assertEqual(slope,bytes.fromhex('0d203a010a0001800001'))
        self.assertEqual(layout,bytes.fromhex('0d2048012800018007010100000000008002e0010000000000000000000000000300000000000000'))
        self.assertEqual(struct.unpack_from('<4H',layout,12),(0,0,640,480))
        self.assertEqual(struct.unpack_from('<4H',layout,20),(0,0,0,0))
        self.assertEqual(layout[28:],bytes.fromhex('000000000300000000000000'))
        self.assertEqual(len(layout[8:]),32)
        self.assertFalse(contract['native_fix_verified'])

    def test_content_gate_rejects_missing_and_tampered_originals(self):
        with tempfile.TemporaryDirectory(dir=ROOT/'runtime/research/display-control-impl') as directory:
            root=Path(directory)
            with self.assertRaisesRegex(ValueError,'original identity'):
                build.contract.guard_assets(root)
            path=root/build.contract.ASSETS[0][0]
            path.parent.mkdir(parents=True)
            path.write_bytes(b'not the original kernel')
            with self.assertRaisesRegex(ValueError,'original identity'):
                build.contract.guard_assets(root)

    def test_original_machine_window_gate(self):
        raw=bytes.fromhex('0123456789abcdef')
        import hashlib
        wanted=hashlib.sha256(raw[2:6]).hexdigest()
        build.contract.verify_window(raw,2,raw[2:6].hex(),wanted)
        with self.assertRaises(ValueError):
            build.contract.verify_window(raw,3,raw[2:6].hex(),wanted)
        with self.assertRaises(ValueError):
            build.contract.verify_window(raw,2,raw[2:6].hex(),'0'*64)

    def test_original_M5_switch_mappings(self):
        raw=(ROOT/'runtime/original-usr/lib/appFw.so').read_bytes()
        self.assertEqual(raw[0x5053504:0x505350a].hex(),'001517191b02')
        self.assertEqual(raw[0x5053644:0x505364a].hex(),'00181d202226')
        targets=[0x3a758f0+struct.unpack('b',bytes([x]))[0]*4 for x in raw[0x5053504:0x505350a]]
        self.assertEqual(targets,[0x3a758f0,0x3a75944,0x3a7594c,0x3a75954,0x3a7595c,0x3a758f8])

    def test_bad_launch_content_does_not_claim_native(self):
        with tempfile.TemporaryDirectory(dir=ROOT/'runtime/research/display-control-impl') as directory:
            out=Path(directory)
            build.save(out/'build-receipt.json',{'status':'failed'})
            with self.assertRaisesRegex(ValueError,'candidate build passed'):
                build.launch_content(out,out/'vmlinux',out)
            self.assertFalse((out/'launch-content.json').exists())


if __name__=='__main__':
    unittest.main()
