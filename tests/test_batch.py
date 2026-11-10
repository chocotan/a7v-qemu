"""Actual small newc readback of independent launch copies; no VM or original assets."""
from pathlib import Path
import sys
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import a7m5_batch as batch


def test_independent_module_cpio_readback(tmp_path):
    prepared = tmp_path/'prepared'
    root = prepared/'root'
    (root/'usr/kmod').mkdir(parents=True)
    (root/'dev').mkdir()
    (root/'dev/console').write_bytes(b'host-placeholder')
    (root/'baseline').write_bytes(b'original-test-baseline')
    out = tmp_path/'runtime/batch'
    out.mkdir(parents=True)
    source = tmp_path/'module.ko'
    source.write_bytes(b'host-fixture-not-kernel-code\x00\xff')
    with patch.object(batch,'PREPARED',prepared), patch.object(batch,'OUT',out), \
         patch.object(batch,'ROOT',tmp_path), patch.object(batch,'MODULES',{'test.ko':'module.ko'}), \
         patch.object(batch,'STATIC_PAYLOADS',{'helper':'module.ko'}):
        copied,image,modules = batch.prepare_launch_root(7)
    assert (root/'dev/console').read_bytes()==b'host-placeholder'
    assert (root/'baseline').read_bytes()==b'original-test-baseline'
    assert not (root/'usr/kmod/test.ko').exists()
    assert (copied/'usr/kmod/test.ko').read_bytes()==source.read_bytes()
    assert (copied/'usr/kmod/test.ko').stat().st_ino!=source.stat().st_ino
    assert image.read_bytes().startswith(b'070701')
    assert modules['usr/kmod/test.ko']['sha256']==batch.digest(source)
    assert modules[batch.STATIC_PAYLOAD_ROOT+'/helper']['sha256']==batch.digest(source)
    assert (copied/batch.STATIC_PAYLOAD_ROOT/'helper').read_bytes()==source.read_bytes()


def test_launch_modules_survive_hardware_isolation():
    import ast
    import re
    tree=ast.parse((ROOT/'tools/a7m5_ui_accept.py').read_text())
    values=[node.value for node in ast.walk(tree) if isinstance(node,ast.Assign) and
            any(isinstance(target,ast.Name) and target.id=='isolate' for target in node.targets)]
    assert len(values)==1
    command=ast.literal_eval(values[0])
    kept=set(re.findall(r'/usr/kmod/([A-Za-z0-9_]+\.ko)',command.split('continue;;',1)[0]))
    assert set(batch.MODULES)<=kept
    assert 'uipcpub-if.ko' not in kept


def test_payload_directory_survives_actual_guest_init_mounts():
    import re
    from a7m5_assets import INIT
    from pathlib import PurePosixPath
    payload=PurePosixPath('/'+batch.STATIC_PAYLOAD_ROOT)
    mounted=re.findall(r'^mount -t \S+ \S+ (\S+)$',INIT,re.M)
    assert '/tmp' in mounted and '/run' in mounted
    assert not any(payload==PurePosixPath(target) or PurePosixPath(target) in payload.parents
                   for target in mounted)

