"""Version resources are explicit virtual inputs, never claims about the original installed release."""
import importlib.util
from pathlib import Path
import json
import pytest

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('virtual_version',ROOT/'source/bootstrap/virtual_version.py')
version=importlib.util.module_from_spec(spec)
spec.loader.exec_module(version)


@pytest.mark.parametrize('text,expected',[('2.00',b'\x00\x02'),('1.01',b'\x01\x01'),
                                         ('0.00',b'\x00\x00'),('99.99',b'\x99\x99'),('12.34',b'\x34\x12')])
def test_explicit_bcd_encoding(text,expected):
    assert version.encode_version(text)==expected


@pytest.mark.parametrize('text',['','2','2.0','02.00','100.00','2.100','-1.00','2.0A',' 2.00','2.00\n'])
def test_version_invalid_input(text):
    with pytest.raises(ValueError): version.encode_version(text)


def test_version_resource_identity_and_truthful_origin(tmp_path):
    root=ROOT/'runtime/prepared/root/usr/lib'
    record=version.generate('2.00',tmp_path,root/'appFw.so',root/'libInfraGetVersion.so')
    assert (tmp_path/'dat4').read_bytes()==b'\x00\x02'
    assert record['kind']=='virtual-current-firmware-version-v1'
    assert record['compatibility_version']=='2.00'
    assert not record['original_installed_product_version_verified'] and not record['Sony_factory_value']
    assert json.loads((tmp_path/'version.json').read_text())==record


def test_version_wrong_reader_rejected(tmp_path):
    bad=tmp_path/'bad.so';bad.write_bytes(b'not a firmware reader')
    with pytest.raises(ValueError):
        version.generate('2.00',tmp_path/'output',ROOT/'runtime/prepared/root/usr/lib/appFw.so',bad)
    assert not (tmp_path/'output').exists()
