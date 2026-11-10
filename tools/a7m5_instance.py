"""Persistent local identity for an isolated UI VM; never Sony factory data."""
import json
import os
from pathlib import Path
import secrets
import stat

from a7m5_assets import ROOT

INSTANCE_ROOT = ROOT / 'runtime/instances'
KIND = 'local-virtual-hardware-identity-v1'


def validate_mac(raw):
    if not isinstance(raw, bytes) or len(raw) != 6:
        raise ValueError('identity must contain exactly six bytes')
    if raw == bytes(6) or raw == b'\xff' * 6 or raw[0] & 3 != 2:
        raise ValueError('identity must be locally administered unicast')
    return raw


def _bounded_path(path):
    path = Path(path).absolute()
    if INSTANCE_ROOT.is_symlink() or not path.parent.resolve().is_relative_to(INSTANCE_ROOT.resolve()):
        raise ValueError('virtual identity must remain in this project instance directory')
    return path


def load_instance(path, expected=None):
    path = _bounded_path(path)
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    try:
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            raise ValueError('instance must be a regular file')
        data = os.read(fd, 257)
        if len(data) > 256:
            raise ValueError('oversized instance file')
        record = json.loads(data)
        if (not isinstance(record, dict) or set(record) != {'kind', 'mac', 'nic'}
                or record['kind'] != KIND or record['nic'] != 'none'
                or not isinstance(record['mac'], str)):
            raise ValueError('wrong instance format or provenance')
        text = record['mac']
        raw = validate_mac(bytes.fromhex(text.replace(':', '')))
        if text != raw.hex(':'):
            raise ValueError('noncanonical instance identity')
        if expected is not None and raw != validate_mac(expected):
            raise ValueError('instance identity changed')
        return raw
    finally:
        os.close(fd)


def create_instance(path):
    """Create once, fsync and read back; malformed existing records are never replaced."""
    path = _bounded_path(path)
    raw = bytearray(secrets.token_bytes(6))
    raw[0] = (raw[0] & 0xfc) | 2
    raw = validate_mac(bytes(raw))
    data = (json.dumps({'kind': KIND, 'mac': raw.hex(':'), 'nic': 'none'}, sort_keys=True) + '\n').encode('ascii')
    try:
        fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
    except FileExistsError:
        return load_instance(path)
    with os.fdopen(fd, 'wb') as stream:
        if stream.write(data) != len(data):
            raise OSError('short identity write')
        stream.flush()
        os.fsync(stream.fileno())
    directory = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(directory)
    finally:
        os.close(directory)
    return load_instance(path, expected=raw)


def sidb_device_node(raw):
    """Projection of the original six-byte UGI setter; no U/L bit inversion."""
    raw = validate_mac(raw)
    return raw[:3] + b'\xff\xfe' + raw[3:]
