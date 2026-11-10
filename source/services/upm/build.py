#!/usr/bin/env python3
"""Build the UI-only UPM module without VM, prepare, or writes to the shared prepared tree."""
import sys
sys.dont_write_bytecode=True
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
from elftools.elf.elffile import ELFFile

ROOT=Path(__file__).resolve().parents[3]
SRC=Path(__file__).resolve().parent
OUT=ROOT/'runtime/research/upm-build'
ORIGINAL_PREP=ROOT/'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
PREP=OUT/'kernel-build'
KERNEL=ROOT/'runtime/research/bootstrap-kmod/ui-mode-resource/official-source/linux-kernel'
KO=ROOT/'runtime/original-usr/kmod/osal_uipc.ko'
VERMAGIC='5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'
OSAL_SHA='0fcc08d7043599458a1c59ab850a44950ed7ed215c83ef071ef971293c6765f0'

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def save(name,data):
    (OUT/name).write_text(json.dumps(data,indent=2,ensure_ascii=False)+'\n')

def inventory(root):
    return {str(p.relative_to(root)):('symlink:'+os.readlink(p) if p.is_symlink() else sha(p))
            for p in sorted(root.rglob('*')) if p.is_file() or p.is_symlink()}

def main():
    OUT.mkdir(parents=True,exist_ok=True)
    (OUT/'tmp').mkdir(exist_ok=True); (OUT/'logs').mkdir(exist_ok=True)
    helper=ROOT/'source/services/kikilog/build.py'
    baseline=json.loads((ROOT/'runtime/research/kikilog-build/build-receipt.json').read_text())
    assert sha(helper)==baseline['sources']['source/services/kikilog/build.py']
    spec=importlib.util.spec_from_file_location('upm_readonly_build_helpers',helper)
    helpers=importlib.util.module_from_spec(spec); spec.loader.exec_module(helpers)
    shared_before=inventory(ORIGINAL_PREP)
    receipt_path=OUT/'build-receipt.json'
    if receipt_path.exists():
        number=len(list(OUT.glob('previous-build-*.json')))+1
        shutil.copyfile(receipt_path,OUT/f'previous-build-{number:03d}.json')
    save('build-receipt.json',{'status':'in_progress','vm_started':False})
    try:
        result=build(baseline,helpers)
    finally:
        unchanged=shared_before==inventory(ORIGINAL_PREP)
        save('shared-prepared-integrity.json',{'all_files_and_symlinks_unchanged':unchanged,
             'before':shared_before,'modules_prepare_repeated':False,'vm_started':False})
        assert unchanged,'shared prepared tree changed'
    result['shared_prepared_all_files_and_symlinks_unchanged']=True
    save('build-receipt.json',result)
    print('UPM_BUILD_PASS',result['artifact']['sha256'],result['artifact']['path'],flush=True)

def build(baseline,helpers):
    env={k:v for k,v in os.environ.items()
         if not k.startswith(('KBUILD_','KCONFIG_')) and k not in
         {'ARCH','CROSS_COMPILE','CC','CFLAGS','CPPFLAGS','LDFLAGS','KCFLAGS','MAKEFLAGS','MFLAGS','LLVM','LLVM_IAS'}}
    env.update(LC_ALL='C',TMPDIR=str(OUT/'tmp'),PYTHONDONTWRITEBYTECODE='1')
    def run(label,args):
        name=f'{len(list((OUT/"logs").glob("*.json")))+1:03d}-{label}'
        result=subprocess.run(args,cwd=OUT,env=env,capture_output=True,text=True)
        (OUT/'logs'/f'{name}.stdout').write_text(result.stdout)
        (OUT/'logs'/f'{name}.stderr').write_text(result.stderr)
        save(f'logs/{name}.json',{'command':args,'returncode':result.returncode})
        print(label,result.returncode,flush=True)
        result.check_returncode()
        return result.stdout
    guarded=list(baseline['prepared_inputs'])
    before={p:sha(ORIGINAL_PREP/p) for p in guarded}
    assert before==baseline['prepared_inputs']
    if not PREP.exists(): shutil.copytree(ORIGINAL_PREP,PREP,symlinks=True)
    assert {p:sha(PREP/p) for p in guarded}==before
    config=(PREP/'.config').read_text()
    for field in ['CONFIG_PREEMPT_RT=y','CONFIG_SMP=y','CONFIG_MODULE_UNLOAD=y',
                  '# CONFIG_MODVERSIONS is not set','# CONFIG_MODULE_SIG is not set']:
        assert field in config,field
    assert (PREP/'include/config/kernel.release').read_text().strip()==VERMAGIC.split()[0]
    assert sha(KO)==OSAL_SHA
    prior=ROOT/'runtime/research/upm-bootstrap'
    historical=json.loads((prior/'validation.json').read_text())
    for name in ['battery_contract.c','battery_contract.h']:
        assert sha(prior/name)==historical['research_files'][name]
    save('handoff.json',{'authoritative':'source/services/upm/',
         'history_frozen':{name:sha(prior/name) for name in ['battery_contract.c','battery_contract.h']},
         'original_windows_recollected':False,'prior_source_evidence_sha256':sha(prior/'evidence.json')})
    native=json.loads((ROOT/'runtime/research/kikilog-build/native-abi.json').read_text())
    assert native['source_sha256']==OSAL_SHA
    kernel_catalog,_,_=helpers.kernel_export_catalog()
    catalog=dict(kernel_catalog); exports=set(); symbols={}; sections={}
    with KO.open('rb') as stream:
        elf=ELFFile(stream); syms=elf.get_section_by_name('.symtab')
        for symbol in syms.iter_symbols():
            if symbol.name and symbol['st_shndx']!='SHN_UNDEF': symbols[symbol.name]=int(symbol['st_value'])
        def cstring(symbol,addend):
            data=elf.get_section(symbol['st_shndx']).data(); at=int(symbol['st_value'])+addend
            return data[at:data.index(b'\0',at)].decode('ascii')
        for section_name,kind in [('.rela__ksymtab','EXPORT_SYMBOL'),('.rela__ksymtab_gpl','EXPORT_SYMBOL_GPL')]:
            section=elf.get_section_by_name(section_name)
            if section is None: continue
            records={}
            for relocation in section.iter_relocations():
                records.setdefault(relocation['r_offset']//12,{})[relocation['r_offset']%12]=relocation
            for index,record in records.items():
                assert set(record)=={0,4,8}
                target=syms.get_symbol(record[0]['r_info_sym'])
                name=cstring(syms.get_symbol(record[4]['r_info_sym']),record[4]['r_addend'])
                namespace=cstring(syms.get_symbol(record[8]['r_info_sym']),record[8]['r_addend'])
                assert name==target.name and record[0]['r_info_type']==261
                assert name not in catalog
                catalog[name]={'kind':kind,'namespace':namespace,'provider':'osal_uipc',
                               'verified_section':section_name,'record':index,'source_sha256':OSAL_SHA}
                if kind=='EXPORT_SYMBOL' and not namespace: exports.add(name)
        wanted=dict(native['functions']); wanted['osal_snd_msg']=0x411c
        for name,address in wanted.items(): assert name in exports and symbols[name]==address,name
        text=elf.get_section_by_name('.text').data()
        pins={0x4128:'f303002a',0x4158:'7f0271f2',0x4164:'173c0012',
              0x4178:'7f0840f2',0x5388:'003c0012'}
        for address,raw in pins.items(): assert text[address:address+4].hex()==raw,hex(address)
        sections={'async_send_prefix':text[0x411c:0x4198].hex(),'stat_query':text[0x5360:0x53b0].hex()}
    save('native-abi.json',{'source_sha256':OSAL_SHA,'reused_evidence_sha256':sha(ROOT/'runtime/research/kikilog-build/native-abi.json'),
         'functions':wanted,'extra_windows':sections,'pins':{hex(k):v for k,v in pins.items()},
         'qid':hex(0x80924222),'source':hex(0x80920021),'body_bytes':16,
         'callback':'void(void *borrowed_body, void *context), four registration arguments',
         'native_queue_high_tag':'8 accepted; low16 queue lookup; bit15=0; complete 80924222 passed to API',
         'owner_generation_pin_verified':False,'vm_started':False})
    extra=OUT/'osal_uipc.symvers'
    extra.write_text(''.join(f'0x00000000\t{name}\tosal_uipc\tEXPORT_SYMBOL\t\n' for name in sorted(exports)))
    module=OUT/'module'; module.mkdir(exist_ok=True)
    shared=OUT/'kikilog'; shared.mkdir(exist_ok=True)
    shared_abi=ROOT/'source/services/kikilog/native_abi.h'
    assert sha(shared_abi)==baseline['sources']['source/services/kikilog/native_abi.h']
    shutil.copyfile(shared_abi,shared/'native_abi.h')
    for path in SRC.iterdir():
        if path.suffix in ('.c','.h') or path.name=='Makefile':
            target=module/path.name
            if not target.exists() or path.read_bytes()!=target.read_bytes(): shutil.copyfile(path,target)
    test=ROOT/'tests/upm/test_service.c'
    host_sources=[SRC/name for name in ['battery_contract.c','battery_contract.h','delivery.c','delivery.h',
                              'factor_contract.c','factor_contract.h','policy.h']]+[test]
    host_hashes={str(p.relative_to(ROOT)):sha(p) for p in host_sources}
    host_receipt=OUT/'host-receipt.json'
    previous=json.loads(host_receipt.read_text()) if host_receipt.exists() else {}
    reusable=previous.get('sources')==host_hashes and previous.get('passed') and len(previous.get('artifacts',{}))==2 and all(
        (OUT/p).exists() and sha(OUT/p)==value for p,value in previous.get('artifacts',{}).items())
    if reusable:
        print('host exact source/test receipt reused',flush=True)
    else:
        artifacts={}
        for label,flags in [('host',['-O2','-pedantic']),
                            ('sanitized',['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer'])]:
            binary=OUT/('test-service-'+label)
            run(label+'-compile',['cc','-std=c11','-Wall','-Wextra','-Werror','-pthread',*flags,
                '-I'+str(SRC),str(test),str(SRC/'battery_contract.c'),str(SRC/'delivery.c'),'-o',str(binary)])
            output=run(label+'-test',[str(binary)])
            assert 'UPM_HOST_PASS hysteresis=19998' in output and 'outstanding=0' in output
            artifacts[binary.name]=sha(binary)
        save('host-receipt.json',{'passed':True,'sources':host_hashes,'artifacts':artifacts,
             'hysteresis_cases_per_configuration':19998,'normal_and_asan_ubsan':True,
             'real_fork_and_thread':True,'native_callbacks_executed':False})
    command=['make','-C',str(KERNEL),'O='+str(PREP),'ARCH=arm64','CROSS_COMPILE=aarch64-linux-gnu-',
             'M='+str(module),'KBUILD_EXTRA_SYMBOLS='+str(extra),'-j4']
    run('external-module',command+['modules'])
    run('actor-abi-probe',command+['actor_abi_probe.o'])
    artifact=module/'a7m5_upm_memory.ko'
    actor=helpers.object_constants(module/'actor_abi_probe.o')
    old_actor=json.loads((ROOT/'runtime/research/kikilog-build/actor-abi.json').read_text())
    for name,value in actor.items(): assert old_actor['compiled_offsets'][name.replace('bc_','kl_',1)]==value,name
    save('actor-abi.json',{'compiled_offsets':actor,'matches_existing_verified_actor':True,
         'existing_receipt_sha256':sha(ROOT/'runtime/research/kikilog-build/actor-abi.json'),
         'saved_cookie_dereference':False,'native_queue_pin':False})
    with artifact.open('rb') as stream:
        elf=ELFFile(stream)
        assert elf['e_machine']=='EM_AARCH64' and elf['e_type']=='ET_REL'
        assert not elf.get_section_by_name('__versions')
        metadata=elf.get_section_by_name('.modinfo').data().split(b'\0')
        for field in [b'license=GPL',b'version=1',b'depends=osal_uipc',('vermagic='+VERMAGIC).encode()]:
            assert field in metadata,field
        assert elf.get_section_by_name('.gnu.linkonce.this_module')['sh_size']==actor['bc_module_size']
        undefined=sorted({s.name for s in elf.get_section_by_name('.symtab').iter_symbols()
                          if s.name and s['st_shndx']=='SHN_UNDEF'})
        relocations=elf.get_section_by_name('.rela.gnu.linkonce.this_module')
        syms=elf.get_section(relocations['sh_link'])
        bindings={hex(r['r_offset']):syms.get_symbol(r['r_info_sym']).name for r in relocations.iter_relocations()}
        assert bindings[hex(actor['bc_module_init'])]=='init_module'
        assert bindings[hex(actor['bc_module_exit'])]=='cleanup_module'
    classified={name:catalog.get(name) for name in undefined}
    ordinary=helpers.ordinary_dependencies(undefined,catalog)
    save('export-class-audit.json',{'all_ordinary':ordinary,'symbols':classified,
         'proprietary_dependency':'osal_uipc','taint_inheritance_expected':True,
         'license_or_export_modification':False})
    assert ordinary,'GPL-only, namespaced or unclassified UND: '+str(classified)
    assert not any(name.startswith('Backup_') for name in undefined)
    assert not {'ktime_get','__mmdrop','of_property_read_string','put_pid'}&set(undefined)
    assert {p:sha(PREP/p) for p in guarded}==before
    assert sha(KO)==OSAL_SHA
    assert sha(shared_abi)==sha(shared/'native_abi.h')==baseline['sources']['source/services/kikilog/native_abi.h']
    run('module-readelf',['aarch64-linux-gnu-readelf','-hW','-SW','-p','.modinfo','-sW',str(artifact)])
    return {'status':'host_and_cross_build_passed','artifact':{
         'path':str(artifact.relative_to(ROOT)),'sha256':sha(artifact),'size':artifact.stat().st_size},
         'sources':{str(p.relative_to(ROOT)):sha(p) for p in [*SRC.iterdir(),test] if p.is_file()},
         'shared_native_abi_sha256':sha(ROOT/'source/services/kikilog/native_abi.h'),
         'undefined':undefined,'vermagic':VERMAGIC,'all_undefined_ordinary_exports':True,
         'module_field_bindings':bindings,'prepared_inputs':before,'prepared_copy_used':True,
         'modules_prepare_repeated':False,'full_kernel_build':False,'host_verified':True,
         'native_owner_generation_pin_verified':False,'wire114_supported':False,
         'module_guest_loaded':False,'original_ap_consumed':False,'original_notify_consumed':False,
         'GUI':False,'power_hw':False,'vm_started':False}

if __name__=='__main__':
    try: main()
    except Exception as error:
        if OUT.exists():
            number=len(list(OUT.glob('failure-*.json')))+1
            failure={'error':repr(error),'vm_started':False}
            save(f'failure-{number:03d}.json',failure)
            save('build-receipt.json',{'status':'failed',**failure,'evidence':f'failure-{number:03d}.json'})
        raise
