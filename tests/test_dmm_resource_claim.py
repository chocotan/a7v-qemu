"""Ordinary buddy allocator contract and exact production init on host fixtures only."""
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

import pytest

ROOT=Path(__file__).resolve().parents[1]
SRC=ROOT/'source/services/dmm-audio'
OUT=ROOT/'runtime/research/dmm-buddy-impl'


def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    value=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(value)
    return value


@pytest.fixture(scope='module')
def api():
    return load('audio_buddy_build',SRC/'build.py')


@pytest.fixture(scope='module')
def catalog(api):
    helper=load('audio_buddy_exports',ROOT/'source/services/kikilog/build.py')
    values,_,_=helper.kernel_export_catalog()
    api.allocator_contract(values)
    return values


def body(text,signature):
    start=text.index(signature)
    begin=text.index('{',start)
    depth=1
    end=begin+1
    while depth:
        depth+=(text[end]=='{')-(text[end]=='}')
        end+=1
    return text[start:end]+'\n'


def test_fixed_allocator_api_boundary(api,catalog,monkeypatch,tmp_path):
    audit=api.allocator_contract(catalog)
    assert audit['nested_claim_implemented'] is False and audit['system_ram_resource_claim'] is False
    assert audit['exports']['request_resource_conflict'] is None
    assert audit['required_order']==11 and audit['max_order']==12
    for name in ['alloc_pages_exact','free_pages_exact','vm_get_page_prot']:
        assert audit['exports'][name]['kind']=='EXPORT_SYMBOL'
        for bad in [None,{'kind':'EXPORT_SYMBOL_GPL','namespace':''},{'kind':'EXPORT_SYMBOL','namespace':'private'}]:
            with pytest.raises(ValueError,match='export classes|namespace'):
                api.allocator_contract(dict(catalog,**{name:bad}))
    for relative in api.ALLOCATOR_SOURCES:
        target=tmp_path/relative
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_bytes((api.KERNEL/relative).read_bytes())
    monkeypatch.setattr(api,'KERNEL',tmp_path)
    monkeypatch.setattr(api,'ROOT',tmp_path)
    (tmp_path/'mm/page_alloc.c').write_text('changed source, reject before parsing')
    with pytest.raises(ValueError,match='source identity'):
        api.allocator_contract(catalog)


def test_allocator_order_config_rejected(api,catalog,monkeypatch,tmp_path):
    config=(api.SHARED/'.config').read_text()
    monkeypatch.setattr(api,'SHARED',tmp_path)
    for name in ['CONFIG_FORCE_MAX_ZONEORDER=12','CONFIG_ARM64_4K_PAGES=y','# CONFIG_MEMORY_HOTPLUG is not set']:
        (tmp_path/'.config').write_text(config.replace(name,'# removed by negative fixture'))
        with pytest.raises(ValueError,match='allocator kernel config'):
            api.allocator_contract(catalog)


@pytest.mark.parametrize('mode,flags',[
    ('o2',['-O2','-pedantic']),
    ('asan-ubsan',['-O2','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie']),
])
def test_extracted_owned_pages_init(api,catalog,mode,flags):
    OUT.mkdir(parents=True,exist_ok=True)
    work=Path(tempfile.mkdtemp(prefix='buddy-host-'+mode+'-',dir=OUT))
    device=(SRC/'device.c').read_text()
    (work/'audio_init_extracted.h').write_text(body(device,'static int init_rc(')+
        body(device,'static int allocate_backing(')+body(device,'static int __init audio_init('))
    (work/'audio_views_extracted.h').write_text(body(device,'static int map_backing(')+body(device,'static int unmap_backing('))
    (work/'audio_identity_extracted.h').write_text(body(device,'int a7m5_dmm_audio_identity('))
    commands=[['cc','-std=c11','-Wall','-Wextra','-Werror',*flags,'-I'+str(SRC),'-I'+str(work),
               str(SRC/'core.c'),str(SRC/'buddy_selfcheck.c'),'-o',str(work/'selfcheck')],
              [str(work/'selfcheck')]]
    sources={str(p.relative_to(ROOT)):api.sha(p) for p in [SRC/'device.c',SRC/'core.c',SRC/'core.h',
             SRC/'dmm_audio_api.h',SRC/'buddy_selfcheck.c',SRC/'build.py',Path(__file__)]}
    receipt={'mode':mode,'sources':sources,'allocator_contract':api.allocator_contract(catalog),
             'native_executed':False,'vm_started':False,'steps':[]}
    env=dict(os.environ,LC_ALL='C',ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',UBSAN_OPTIONS='halt_on_error=1')
    for index,command in enumerate(commands):
        result=subprocess.run(command,cwd=ROOT,env=env,text=True,capture_output=True,timeout=60)
        (work/f'{index}.stdout').write_text(result.stdout)
        (work/f'{index}.stderr').write_text(result.stderr)
        receipt['steps'].append({'command':command,'returncode':result.returncode})
        (work/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
        assert result.returncode==0,result.stderr
    assert result.stdout.startswith('DMM_BUDDY_HOST_PASS ')
    parsed=json.loads(result.stdout.split(' ',1)[1])
    assert parsed['checks']>100 and parsed['native_executed'] is False and parsed['vm_started'] is False
    receipt.update(passed=True,result=parsed,binary_sha256=api.sha(work/'selfcheck'),
                   generated_sha256={p.name:api.sha(p) for p in work.glob('*_extracted.h')})
    (work/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')


def test_native_guards_and_protocol_preserved():
    device=(SRC/'device.c').read_text()
    assert 'BUILD_BUG_ON(IS_ENABLED(CONFIG_MEMORY_HOTPLUG))' in device
    assert 'BUILD_BUG_ON(CONFIG_FORCE_MAX_ZONEORDER!=12)' in device
    allocation=body(device,'static int allocate_backing(')
    for guard in ['alloc_pages_exact(DA_RESERVED,GFP_KERNEL|__GFP_ZERO)',
                  'page_to_pfn(virt_to_page(ddr_backing))','da_layout_valid(ddr_base,DA_RESERVED',
                  'pfn_in_present_section(pfn)','early_section(__pfn_to_section(pfn))',
                  'valid_section(__pfn_to_section(pfn))','PageReserved(pfn_to_page(pfn))','if (!valid || reserved || !contiguous)',
                  'READ_ONCE(((unsigned char *)ddr_backing)[j])']:
        assert guard in allocation
    init=body(device,'static int __init audio_init(')
    assert init.index('runtime_assets()')<init.index('machine_guard()')<init.index('allocate_backing()')<init.index('da_initialize(')<init.index('misc_register(')<init.index('__module_get(')
    assert init.count('free_pages_exact(ddr_backing,DA_RESERVED)')==1
    assert not re.search(r'\b(request_mem_region|release_mem_region|request_resource_conflict|request_resource|ioremap|vmap|vunmap|pgprot_writecombine|pgprot_noncached)\s*\(',device)
    assert 'DA_BASE' not in device and 'DA_RESERVATION_TOKEN' not in device
    mapping=body(device,'static int audio_mmap(')
    for guard in ['da_actor_equal(&state.actor,&a)','da_resolve(&state,&a,&state.slot[i].lease',
                  'VM_DONTCOPY|VM_DONTEXPAND|VM_DONTDUMP','VM_MAYEXEC','VM_GROWSDOWN|VM_GROWSUP|VM_HUGETLB|VM_LOCKED',
                  'physical!=state.base+(u64)i*DA_VIEW','vm_get_page_prot(vma->vm_flags)']:
        assert guard in mapping
