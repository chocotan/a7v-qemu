"""Unit063a owned-pages source/host contract. Never starts a VM or loads a module."""
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

import pytest

ROOT=Path(__file__).resolve().parents[1]
SRC=ROOT/'source/services/dmm-audio'
OUT=ROOT/'runtime/research/dmm-buddy-impl'


def module(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    value=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(value)
    return value


@pytest.fixture(scope='module')
def build_api():
    return module('test_dmm_audio_build',SRC/'build.py')


def test_allocator_and_transport_host(build_api):
    receipt=OUT/'host-receipt.json'
    if receipt.exists():
        r=json.loads(receipt.read_text())
        current=all(build_api.sha(ROOT/p)==digest for p,digest in r['sources'].items())
        if current and r.get('passed'):
            assert set(r['runs'])=={'o2','asan-ubsan'}
            for name,result in r['runs'].items():
                assert build_api.sha(OUT/('selfcheck-'+name))==result['binary_sha256']
                assert result['result']['full_readback_bytes']==0x200400
                assert result['result']['native_allocation_query_implemented'] is True
                assert result['result']['dma_verified'] is False
                assert result['result']['vm_started'] is False
            return
    OUT.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='pytest-host-',dir=OUT) as work:
        binary=Path(work)/'selfcheck'
        subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-pthread',
                        str(SRC/'core.c'),str(SRC/'selfcheck.c'),'-o',str(binary)],check=True)
        text=subprocess.check_output([str(binary)],text=True)
        assert text.startswith('DMM_AUDIO_HOST_PASS ')
        assert json.loads(text.split(' ',1)[1])['full_readback_bytes']==0x200400


def test_no_fixed_reservation_requirement(build_api):
    assert build_api.check_cmdline('console=ttyS0')==[]
    assert build_api.check_cmdline('')==[]
    valid='memrsv=0x1000@0x229a00000:ex memrsv=0x5b00000@0x23f500000:uc'
    assert build_api.check_cmdline(valid)==[(0x229a00000,0x229a01000),(0x23f500000,0x245000000)]
    for cmdline in ['memrsv=0x1000@0x2fffff800:uc','memrsv=0@0x200000000:ex',
                    'memrsv=0x1000@0x224000000:uc memrsv=0x1000@0x224000000:uc',
                    'memrsv=broken','console=ttyS0\x00']:
        with pytest.raises(ValueError):
            build_api.check_cmdline(cmdline)


def test_complete_original_kemco_reservations(build_api):
    kemco=build_api.original_cmdline()
    original=build_api.check_cmdline(kemco)
    assert len(original)==sum(t.startswith('memrsv=') for t in kemco.split())==18
    assert (0x214200000,0x223a00000) in original
    with pytest.raises(ValueError,match='overlapping reservations'):
        build_api.reservation_ranges('memrsv=0x402000@0x222000000:uc '+kemco)


def test_original_content_guard_fails_before_parse():
    evidence=module('test_dmm_audio_evidence',SRC/'evidence.py')
    with pytest.raises(ValueError,match='original asset'):
        evidence.verify([('runtime/prepared/root/cp/DmmCfg.bin','/cp/DmmCfg.bin','0'*64)],('', ''))


def test_launch_preflight_content_and_dynamic_ddr(build_api,monkeypatch,tmp_path):
    receipt=OUT/'build-receipt.json'
    if not receipt.exists() or json.loads(receipt.read_text()).get('status')!='host_and_cross_build_passed':
        pytest.skip('requires an actual cross-built candidate')
    guest=tmp_path/'guest'
    (guest/'system').mkdir(parents=True)
    kernel=guest/'system/vmlinux.bin'
    kernel.write_bytes(b'host-only preflight fixture')
    dtb=tmp_path/'fixture.dtb'
    dtb.write_bytes(b'host-only decoder fixture')
    assets=[('unused','/system/vmlinux.bin',build_api.sha(kernel))]
    r=json.loads(receipt.read_text())
    deployed=guest/'usr/kmod/a7m5_dmm_audio.ko'
    deployed.parent.mkdir(parents=True)
    shutil.copyfile(ROOT/r['artifact']['path'],deployed)
    model='model = "A7M5 isolated QEMU bring-up"; '
    memory='memory@200000000 { reg = <0x02 0x00 0x01 0x00>; }; '
    initrd='linux,initrd-start = <0x02 0x08000000>; linux,initrd-end = <0x02 0x0b000000>; '
    dts=model+memory+initrd+'bootargs = "console=ttyS0";'
    saved={}
    monkeypatch.setattr(build_api,'run',lambda *args:dts)
    monkeypatch.setattr(build_api,'save',lambda name,value:saved.update({name:value}))
    build_api.verify_launch(guest,kernel,dtb,assets)
    value=saved['launch-content.json']
    assert value['vm_started'] is False and value['native_runtime_verified'] is False
    assert value['native_allocation_query_implemented'] is True
    assert value['reservation_ranges']==[] and value['ddr_range']==[0x200000000,0x300000000]
    assert value['actual_base_observed'] is False and value['system_ram_resource_claim'] is False
    for bad_initrd in ['',
                       'linux,initrd-start = <0x02 0x08000000>; linux,initrd-end = <0x02 0x08000000>; ',
                       'linux,initrd-start = <0x03 0>; linux,initrd-end = <0x03 0x1000>; ']:
        dts=model+memory+bad_initrd+'bootargs = "console=ttyS0";'
        with pytest.raises(ValueError,match='initrd'):
            build_api.verify_launch(guest,kernel,dtb,assets)
    dts=model+memory+initrd+'bootargs = "console=ttyS0";'
    kernel.write_bytes(b'changed after content receipt')
    with pytest.raises(ValueError,match='launch original'):
        build_api.verify_launch(guest,kernel,dtb,assets)
    kernel.write_bytes(b'host-only preflight fixture')
    for bad_dts,reason in [(dts.replace('<0x02 0x00 0x01 0x00>','<0x02 0x00 0x00 0x10000000>'),'4GiB'),
                           (dts.replace('A7M5 isolated QEMU bring-up','wrong model'),'DT model'),
                           (dts+' bootargs = "console=ttyS0";','one literal bootargs')]:
        old=dts; dts=bad_dts
        with pytest.raises(ValueError,match=reason):
            build_api.verify_launch(guest,kernel,dtb,assets)
        dts=old
    with deployed.open('r+b') as stream:
        first=stream.read(1); stream.seek(0); stream.write(bytes([first[0]^1]))
    with pytest.raises(ValueError,match='deployed audio module'):
        build_api.verify_launch(guest,kernel,dtb,assets)


def test_cross_build_receipt_when_present(build_api):
    path=OUT/'build-receipt.json'
    if not path.exists():
        pytest.skip('cross build is an explicit separate build.py command')
    r=json.loads(path.read_text())
    assert r['status']=='host_and_cross_build_passed'
    for relative,digest in r['sources'].items():
        assert build_api.sha(ROOT/relative)==digest, relative
    assert build_api.sha(ROOT/r['artifact']['path'])==r['artifact']['sha256']
    assert r['all_dependencies_ordinary_exports'] is True
    assert r['system_ram_resource_claim'] is False
    assert r['owned_pages_allocator_implemented'] is True
    assert r['module_version']==r['bridge_abi']==3
    assert r['allocator_api_audit']['required_order']==11
    assert r['allocator_api_audit']['exports']['alloc_pages_exact']['kind']=='EXPORT_SYMBOL'
    assert r['allocator_api_audit']['exports']['free_pages_exact']['kind']=='EXPORT_SYMBOL'
    assert r['allocator_api_audit']['exports']['request_resource_conflict'] is None
    assert r['allocator_api_audit']['memory_hotplug'] is False
    assert r['native_allocation_query_implemented'] is True
    assert r['native_runtime_verified'] is False and r['actual_base_observed'] is False
    assert r['dma_verified'] is False and r['global_public_registration'] is False and r['vm_started'] is False
    assert r['whole_root21_owned'] is False and r['fixed_audio_reservation_required'] is False
    assert r['original_root21']=={'base':0x222000000,'bytes':0x10d00000,'end':0x232d00000}
    assert r['functional_placement']=={'base':'runtime allocator result','bytes':0x402000,'ddr_range':[0x200000000,0x300000000]}
