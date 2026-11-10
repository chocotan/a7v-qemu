"""Build identity checks; native allocations and original AP consumption are separate evidence."""
import hashlib
import json
from pathlib import Path

from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[1]


def test_native_tee_module_identity():
    receipt = json.loads((ROOT / 'runtime/research/tee-transport-impl/build-receipt.json').read_text())
    assert receipt['status'] == 'passed'
    assert receipt['profile'] == 'virtual-tee-unavailable-v1'
    assert receipt['TA_available'] is False and receipt['cipher_executed'] is False
    assert receipt['physical_secure_world'] is False
    assert set(receipt['GPL_dependencies']) == {'tee_device_alloc', 'tee_device_register', 'tee_device_unregister', '__get_task_comm'}
    assert receipt['host_policy_checks'] == ['O2', 'ASanUBSan']
    for name, digest in receipt['sources'].items():
        assert hashlib.sha256((ROOT / name).read_bytes()).hexdigest() == digest
    artifact = ROOT / receipt['artifact']['path']
    assert hashlib.sha256(artifact.read_bytes()).hexdigest() == receipt['artifact']['sha256']
    with artifact.open('rb') as stream:
        elf = ELFFile(stream)
        metadata = elf.get_section_by_name('.modinfo').data().split(b'\0')
        assert b'license=GPL' in metadata and b'version=1' in metadata
        symbols = {s.name for s in elf.get_section_by_name('.symtab').iter_symbols()
                   if s['st_shndx'] == 'SHN_UNDEF' and s.name}
        assert {'tee_device_alloc', 'tee_device_register', 'alloc_pages_exact', 'free_pages_exact'} <= symbols
        assert not any(name.startswith('osal_') for name in symbols)
