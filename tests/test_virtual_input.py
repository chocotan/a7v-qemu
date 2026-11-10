"""Owned virtual physical input: real host queue/free and exact original configuration contract. No VM."""
import ctypes
import importlib.util
from pathlib import Path
import struct
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'source/services/virtual-input'


@pytest.fixture(scope='module')
def builder():
    spec = importlib.util.spec_from_file_location('test_virtual_input_builder', SOURCE / 'build.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


@pytest.fixture(scope='module')
def host_build(builder, tmp_path_factory):
    out = tmp_path_factory.mktemp('virtual-input-host')
    qid = 0x807a0060
    results = builder.host_checks(out, qid, builder.runner(out))
    return out, qid, results


def test_owned_queue_sync_status_and_message_frees(host_build):
    _, _, results = host_build
    assert set(results) == {'O2', 'asan-ubsan'}
    for run in results.values():
        assert run['result']['assertions'] > 30000
        assert run['result']['normal_consumed'] == 3072
        assert run['result']['extra_consumed'] == 5
        assert run['result']['status_24B_freed'] == 6155
        assert run['result']['native_execution'] is False


def test_compiled_blob_matches_original_button_and_media_bindings(builder, host_build):
    import json
    out, qid, _ = host_build
    blob = (out / 'input-config.bin').read_bytes()
    rows = builder.verify_blob(blob, qid)
    evidence = json.loads((ROOT / 'runtime/research/input-event-v38/ap-bindings/bindings.json').read_text())
    original = (ROOT / 'runtime/original-usr/lib/appFw.so').read_bytes()
    for row in rows:
        physical = row[2]
        matches = [r for r in evidence['bindings'] if r['physical32'] == physical]
        assert len(matches) == 1
        entry = matches[0]
        offset = int(entry['file_offset'], 16)
        assert original[offset:offset+12] == struct.pack('<3I', physical, physical, 0x7ffffffe)
        assert entry['logical32'] == physical
    assert sum(r[9] == qid for r in rows) == 6
    assert [row[2] for row in rows[6:]] == [0x0c000003, 0x0c000004]
    assert all(row[9] == 0 and row[8] == 0x40 for row in rows[6:])
    assert all(row[8] == 0 for row in rows[:6])
    original_obj = (ROOT / 'runtime/original-usr/lib/libObj.so').read_bytes()
    assert original_obj[0xd2160:0xd2168] == bytes.fromhex('422040b9e2023037')
    normal_rows = list(struct.iter_unpack('<3I',original[0x3c97370:0x3c97370+1085*12]))
    for key in (0x0c000003,0x0c000004):
        assert normal_rows.count((key,key,0x7ffffffe)) == 1
    assert len(rows) == 8
    for row_index, flags in [(6,0),(7,0),(6,0xc0),(7,0x41),(0,0x40)]:
        corrupted = bytearray(blob)
        struct.pack_into('<I',corrupted,16+row_index*48+32,flags)
        with pytest.raises(ValueError, match='input routing row policy'):
            builder.verify_blob(corrupted,qid)
    for offset in (16 + 6*48 + 36, 16 + 7*48 + 36):
        corrupted = bytearray(blob)
        struct.pack_into('<I', corrupted, offset, qid)
        with pytest.raises(ValueError, match='input routing row policy'):
            builder.verify_blob(corrupted, qid)


@pytest.mark.parametrize('text', ['0', '-1', '0x100000000', '0xa5a5a5a5', '0x80ff0020',
                                  '0x807a8001', '0x007a0060', '0x807a0000'])
def test_qid_has_no_zero_default_alias_or_foreign_route(builder, text):
    with pytest.raises(ValueError):
        builder.qid_value(text)


def test_build_requires_explicit_queue():
    result = subprocess.run(['python3', '-B', str(SOURCE / 'build.py')], capture_output=True, text=True)
    assert result.returncode == 2
    assert '--status-qid' in result.stderr


def test_config_requires_generated_header(tmp_path):
    result = subprocess.run(['cc', '-std=c11', '-O2', '-c', str(ROOT / 'source/bootstrap/input-config.c'),
                             '-o', str(tmp_path / 'config.o')], capture_output=True, text=True)
    assert result.returncode != 0
    assert 'virtual_input_config_generated.h' in result.stderr


def test_selected_queue_reaches_only_six_button_rows(builder, tmp_path):
    blobs = []
    for index, qid in enumerate((0x807a0060, 0x807a0061)):
        generated = tmp_path / str(index)
        builder.generate_header(generated / 'virtual_input_config_generated.h', qid)
        library = generated / 'config.so'
        subprocess.run(['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(generated), str(ROOT / 'source/bootstrap/input-config.c'),
                        '-o', str(library)], check=True, capture_output=True)
        api = ctypes.CDLL(str(library))
        api.a7m5_input_config_read.argtypes = [ctypes.c_char_p, ctypes.c_uint32, ctypes.c_void_p]
        api.a7m5_input_config_read.restype = ctypes.c_int
        api.a7m5_input_config_status_qid.restype = ctypes.c_uint32
        output = ctypes.create_string_buffer(builder.CONFIG_BYTES)
        assert api.a7m5_input_config_status_qid() == qid
        assert api.a7m5_input_config_read(builder.PROFILE.encode(), 0x7a0001, output) == builder.CONFIG_BYTES
        builder.verify_blob(output.raw, qid)
        blobs.append(struct.unpack('<104I', output.raw))
    assert [i for i, (left, right) in enumerate(zip(*blobs)) if left != right] == [13 + 12*i for i in range(6)]
