"""The explicit cold profile must survive the same C projection used by the service."""
import ctypes
import json
from pathlib import Path
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_explicit_cold_profile_with_service_projection(tmp_path):
    profile = json.loads((ROOT / 'source/bootstrap/cold-ui-boot.json').read_text())
    fields = profile['fields']
    assert [f['body_offset'] for f in fields] == list(range(4, 40, 4))
    assert all(f['provenance'] for f in fields)
    assert profile['physical_record_verified'] is False
    assert profile['instance_facts']['apo_resume'] is False
    wire = struct.pack('<10I', 0x920111, *(f['raw'] for f in fields))
    library = tmp_path / 'boot.so'
    subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                    str(ROOT / 'source/services/boot-factor/core.c'), '-o', str(library)], check=True)
    project = ctypes.CDLL(str(library)).bf_project_domains
    project.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_uint32)]
    project.restype = ctypes.c_uint32
    output = (ctypes.c_uint32 * 9)()
    assert project(wire, len(wire), output) == 0
    # PowerButton, explicit cold, classification path1, released keys, non-BIS,
    # attr checks active, no APO, no special mode, explicit video selector projection.
    assert list(output) == [2, 0, 1, 0, 0, 0, 0, 0, 1]
