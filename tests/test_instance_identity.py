"""Virtual SIDB identity has stable ownership and never adopts arbitrary factory bytes."""
import json
import os
from pathlib import Path
import subprocess
import sys

import pytest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import a7m5_instance as identity


def test_persistent_local_identity_and_sidb_projection(tmp_path, monkeypatch):
    monkeypatch.setattr(identity, 'INSTANCE_ROOT', tmp_path)
    path = tmp_path / 'menu-ui-v1.json'
    mac = identity.create_instance(path)
    before = path.read_bytes()
    assert identity.create_instance(path) == identity.load_instance(path, expected=mac) == mac
    assert path.read_bytes() == before and mac[0] & 3 == 2
    assert identity.sidb_device_node(mac) == mac[:3] + b'\xff\xfe' + mac[3:]
    result = subprocess.run([sys.executable, '-B', '-c',
        'import sys; from pathlib import Path; sys.path.insert(0,sys.argv[1]); '
        'import a7m5_instance as x; x.INSTANCE_ROOT=Path(sys.argv[2]); '
        'print(x.load_instance(Path(sys.argv[3])).hex())',
        str(ROOT / 'tools'), str(tmp_path), str(path)], capture_output=True, text=True, check=True)
    assert result.stdout.strip() == mac.hex()
    assert json.loads(before)['nic'] == 'none'


def test_invalid_identity_never_silently_recreated(tmp_path, monkeypatch):
    monkeypatch.setattr(identity, 'INSTANCE_ROOT', tmp_path)
    for raw in [b'', bytes(5), bytes(7), bytes(6), b'\xff' * 6,
                b'\x01abcde', b'\x00abcde', b'\x03abcde']:
        with pytest.raises(ValueError):
            identity.validate_mac(raw)
    path = tmp_path / 'bad.json'
    for data in [b'{', b'x' * 257,
                 json.dumps({'kind': identity.KIND, 'nic': 'ethernet', 'mac': '02:00:00:00:00:01'}).encode(),
                 json.dumps({'kind': identity.KIND, 'nic': 'none', 'mac': '02:AA:00:00:00:01'}).encode(),
                 json.dumps({'kind': identity.KIND, 'nic': 'none', 'mac': '020000000001'}).encode()]:
        path.write_bytes(data)
        with pytest.raises(ValueError):
            identity.create_instance(path)
        assert path.read_bytes() == data
    path.unlink()
    target = tmp_path / 'target.json'
    identity.create_instance(target)
    path.symlink_to(target)
    with pytest.raises(OSError):
        identity.load_instance(path)
    with pytest.raises(ValueError):
        identity.create_instance(tmp_path.parent / 'outside-instance.json')
    fifo = tmp_path / 'fifo'
    os.mkfifo(fifo)
    with pytest.raises(ValueError):
        identity.load_instance(fifo)
