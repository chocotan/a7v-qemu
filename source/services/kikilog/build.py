#!/usr/bin/env python3
"""Build only the Kikilog slice using the existing prepared tree, without prepare/config changes."""
import hashlib,json,os,re,shutil,struct,subprocess
from pathlib import Path
from elftools.elf.elffile import ELFFile
ROOT=Path(__file__).resolve().parents[3]
SRC=Path(__file__).resolve().parent
OUT=ROOT/'runtime/research/kikilog-build'
PREP=ROOT/'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
KERNEL=ROOT/'runtime/research/bootstrap-kmod/ui-mode-resource/official-source/linux-kernel'
VERMAGIC='5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'
KO=ROOT/'runtime/original-usr/kmod/osal_uipc.ko'
EXPECTED='0fcc08d7043599458a1c59ab850a44950ed7ed215c83ef071ef971293c6765f0'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def save(name,obj): (OUT/name).write_text(json.dumps(obj,indent=2)+'\n')
def kernel_export_catalog():
    image=ROOT/'runtime/imports/dev/vmlinux.bin'
    symbols_path=ROOT/'runtime/research/kernel/main-kallsyms.tsv'
    assert sha(image)=='b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3'
    assert sha(symbols_path)=='314f8f5a88229243c7a6c17a4bdca7e62d44d7585379070ddb9b0f61ff21ab87'
    symbols={r[2]:int(r[0],16) for line in symbols_path.read_text().splitlines()[1:] if len(r:=line.split('\t'))>=3}
    raw=image.read_bytes(); catalog={}
    for suffix,kind in [('', 'EXPORT_SYMBOL'),('_gpl','EXPORT_SYMBOL_GPL')]:
        start,end=symbols['__start___ksymtab'+suffix],symbols['__stop___ksymtab'+suffix]
        assert (end-start)%12==0
        for at in range(start,end,12):
            target,name_rel,namespace_rel=struct.unpack_from('<iii',raw,at)
            string_at=at+4+name_rel;ns_at=at+8+namespace_rel
            name=raw[string_at:raw.index(b'\0',string_at)].decode()
            namespace=raw[ns_at:raw.index(b'\0',ns_at)].decode()
            assert symbols['__ksymtab_'+name]==at and symbols[name]==at+target and name not in catalog
            catalog[name]={'kind':kind,'namespace':namespace,'provider':'vmlinux','record_offset':hex(at),
                           'table_range':[hex(start),hex(end)],'target_offset':hex(at+target),'raw_hex':raw[at:at+12].hex()}
    return catalog,raw,symbols
def ordinary_dependencies(names,catalog):
    return all(name in catalog and catalog[name]['kind']=='EXPORT_SYMBOL' and not catalog[name]['namespace'] for name in names)
def object_constants(path):
    with path.open('rb') as f:
        elf=ELFFile(f); result={}
        for symbol in elf.get_section_by_name('.symtab').iter_symbols():
            if symbol['st_info']['type']=='STT_OBJECT' and symbol['st_size']==8 and isinstance(symbol['st_shndx'],int):
                data=elf.get_section(symbol['st_shndx']).data()
                result[symbol.name]=struct.unpack_from('<Q',data,symbol['st_value'])[0]
        return result
def main():
    OUT.mkdir(parents=True,exist_ok=True);(OUT/'tmp').mkdir(exist_ok=True)
    logs=OUT/'logs';logs.mkdir(exist_ok=True)
    env={k:v for k,v in os.environ.items() if not k.startswith(('KBUILD_','KCONFIG_')) and k not in {'ARCH','CROSS_COMPILE','CC','CFLAGS','KCFLAGS','MAKEFLAGS','LLVM','LLVM_IAS'}}
    env.update(LC_ALL='C',TMPDIR=str(OUT/'tmp'),PYTHONDONTWRITEBYTECODE='1')
    def run(label,args):
        n=len(list(logs.glob('*.json')))+1;name=f'{n:03d}-{label}'
        r=subprocess.run(args,cwd=ROOT,env=env,capture_output=True,text=True)
        (logs/(name+'.stdout')).write_text(r.stdout);(logs/(name+'.stderr')).write_text(r.stderr)
        save('logs/'+name+'.json',{'command':args,'rc':r.returncode})
        print(label,r.returncode,flush=True);r.check_returncode();return r.stdout
    guarded=['.config','Module.symvers','include/config/kernel.release','include/config/auto.conf','include/generated/autoconf.h','include/generated/utsrelease.h']
    before={x:sha(PREP/x) for x in guarded}
    history=OUT/'v1-history'
    v1=json.loads((history/'build-receipt.json').read_text())
    assert before==v1['prepared_inputs'], 'prepared tree changed since v1'
    preserved=json.loads((history/'preservation.json').read_text())
    assert all(sha(history/p)==wanted for p,wanted in preserved['files'].items()), 'v1 history changed'
    kernel_catalog,raw_image,kernel_symbols=kernel_export_catalog()
    v1_classes={name:kernel_catalog[name] for name in v1['undefined'] if name in kernel_catalog}
    gpl_v1=sorted(name for name,row in v1_classes.items() if row['kind']!='EXPORT_SYMBOL')
    assert gpl_v1==['__mmdrop','ktime_get','of_property_read_string','put_pid']
    assert not ordinary_dependencies(gpl_v1,kernel_catalog)
    for name in ['of_get_property','jiffies','jiffies64_to_msecs']:
        assert ordinary_dependencies([name],kernel_catalog), name
    save('v1-export-class-audit.json',{'original_v29_rejection_preserved':True,'gpl_only':gpl_v1,'symbols':v1_classes,
        'rule':'any proprietary dependency requires ordinary exports only; license/loader/export tables unchanged'})
    config=(PREP/'.config').read_text()
    assert 'CONFIG_PREEMPT_RT=y' in config and 'CONFIG_SMP=y' in config and 'CONFIG_MODULE_UNLOAD=y' in config
    assert '# CONFIG_MODVERSIONS is not set' in config and '# CONFIG_MODULE_SIG is not set' in config
    assert (PREP/'include/config/kernel.release').read_text().strip()==VERMAGIC.split()[0]
    assert sha(KO)==EXPECTED
    functions={};exports=set();windows=[]
    with KO.open('rb') as f:
        e=ELFFile(f);sy=e.get_section_by_name('.symtab');text=e.get_section_by_name('.text');data=text.data()
        for s in sy.iter_symbols():
            if s['st_info']['type']=='STT_FUNC' and s['st_shndx']!='SHN_UNDEF':functions[s.name]=int(s['st_value'])
        rr=e.get_section_by_name('.rela__ksymtab')
        for r in rr.iter_relocations():
            if r['r_offset']%12==0:
                s=sy.get_symbol(r['r_info_sym'])
                if s.name and s['st_shndx']!='SHN_UNDEF' and r['r_info_type']==261:exports.add(s.name)
        wanted={'osal_reg_msg_queue_cb':0x5160,'osal_reg_sync_msg_queue_cb':0x3f28,'osal_unreg_msg_queue_cb':0x4018,
                'osal_msg_size':0x64d0,'osal_set_msg_src':0x64e4,'osal_get_msg_src':0x64ec,
                'osal_valloc_msg_wait':0x4ab4,'osal_snd_sync_msg':0x4744,'osal_free_msg':0x4c5c,'osal_stat_msgq':0x5360}
        for name,va in wanted.items():assert name in exports and functions[name]==va,name
        for a,b,label in [(0x2e08,0x2e54,'body/context wrapper'),(0x3f28,0x40dc,'register/unregister'),
                          (0x5160,0x530c,'async register'),(0x5360,0x53b0,'query masks low16'),
                          (0x39f8,0x3adc,'query 4 words'),(0x64d0,0x64f4,'size/source'),
                          (0x4744,0x4760,'sync send wrapper'),(0x44a4,0x460c,'sync borrowing'),
                          (0x4ab4,0x4b1c,'allocate four args'),(0x4c5c,0x4da4,'free two args')]:
            raw=data[a:b];windows.append({'section':'.text','offset':hex(a),'file_offset':hex(text['sh_offset']+a),'label':label,'raw_hex':raw.hex(),'sha256':hashlib.sha256(raw).hexdigest()})
        for va,raw in [(0x2e2c,'820642a9'),(0x2e30,'a0620091'),(0x64d4,'00805fb8'),(0x64e4,'01401fb8')]:assert data[va:va+4].hex()==raw,hex(va)
    save('native-abi.json',{'source_sha256':EXPECTED,'exports':sorted(exports),'functions':wanted,'windows':windows,
                         'callback':'void(void *borrowed_body,void *context)','query':'int(u32,struct{u32 queued,async_callbacks,broadcast,sync_callback;}*)',
                         'owner_generation_pin':False,'sync_window_only':True,'vm_started':False})
    extra=OUT/'osal_uipc.symvers'
    extra.write_text(''.join(f'0x00000000\t{x}\tosal_uipc\tEXPORT_SYMBOL\t\n' for x in sorted(exports)))
    module=OUT/'module';module.mkdir(exist_ok=True)
    for name in ['Makefile','device.c','core.c','core.h','native_abi.h','policy.h','actor_abi_probe.c']:
        if not (module/name).exists() or (module/name).read_bytes()!=(SRC/name).read_bytes():
            shutil.copyfile(SRC/name,module/name)
    test=ROOT/'tests/kikilog/test_core.c'
    core_inputs=[SRC/'core.c',SRC/'core.h',test]
    if all(sha(p)==v1['sources'][str(p.relative_to(ROOT))] for p in core_inputs):
        assert v1['host_core_verified']
        core_host_evidence='carried_forward_hash_identical_v1_normal_and_asan_ubsan'
        print('host-core: unchanged v1 source/test evidence reused',flush=True)
    else:
        base=['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-I'+str(SRC),str(test),str(SRC/'core.c')]
        run('host-compile',base+['-o',str(OUT/'host-core')]);run('host-test',[str(OUT/'host-core')])
        run('sanitizer-compile',base+['-fsanitize=address,undefined','-fno-omit-frame-pointer','-o',str(OUT/'host-core-sanitized')])
        run('sanitizer-test',[str(OUT/'host-core-sanitized')])
        core_host_evidence='normal_and_asan_ubsan_executed_this_build'
    policy_test=ROOT/'tests/kikilog/test_policy.c'
    policy_base=['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-pthread','-I'+str(SRC),str(policy_test)]
    run('policy-compile',policy_base+['-o',str(OUT/'host-policy')]);run('policy-test',[str(OUT/'host-policy')])
    run('policy-sanitizer-compile',policy_base+['-fsanitize=address,undefined','-fno-omit-frame-pointer','-o',str(OUT/'host-policy-sanitized')])
    run('policy-sanitizer-test',[str(OUT/'host-policy-sanitized')])
    run('module',['make','-C',str(KERNEL),'O='+str(PREP),'ARCH=arm64','CROSS_COMPILE=aarch64-linux-gnu-',
                  'M='+str(module),'KBUILD_EXTRA_SYMBOLS='+str(extra),'-j4','modules'])
    artifact=module/'a7m5_kikilog_memory.ko'
    run('actor-abi-probe',['make','-C',str(KERNEL),'O='+str(PREP),'ARCH=arm64','CROSS_COMPILE=aarch64-linux-gnu-',
                           'M='+str(module),'actor_abi_probe.o'])
    actor_abi=object_constants(module/'actor_abi_probe.o')
    baseline_abi=object_constants(PREP.parent/'module/a7m5_abi_probe.o')
    for actual,expected in [('kl_module_size','a7m5_sizeof_module'),('kl_module_name','a7m5_module_name_offset'),
            ('kl_module_init','a7m5_module_init_offset'),('kl_module_exit','a7m5_module_exit_offset'),
            ('kl_module_core_layout','a7m5_module_core_layout_offset'),('kl_module_init_layout','a7m5_module_init_layout_offset'),
            ('kl_task_canary','a7m5_task_stack_canary_offset')]:
        assert actor_abi[actual]==baseline_abi[expected], actual
    assert actor_abi['kl_task_tgid']==0x444 and actor_abi['kl_task_canary']==0x448
    save('actor-abi.json',{'compiled_offsets':actor_abi,'existing_verified_probe':baseline_abi,
        'existing_probe_sha256':sha(PREP.parent/'module/a7m5_abi_probe.o'),
        'semantics':'read current/live group_leader only; saved tgid/start times and integer address cookies; no reference/pointer dereference of expired objects',
        'host_lifecycle':'fork/inherited-fd/pthread actual; exec/pid-reuse/dead-cookie identity cases modeled',
        'native_qid_pin':False,'vm_started':False})
    info=run('module-elf',['readelf','-hW','-SW','-p','.modinfo','-sW',str(artifact)])
    assert 'AArch64' in info and 'vermagic='+VERMAGIC in info and 'osal_uipc' in info
    with artifact.open('rb') as f:
        e=ELFFile(f);assert not e.get_section_by_name('__versions')
        metadata=e.get_section_by_name('.modinfo').data().split(b'\0')
        assert b'license=GPL' in metadata and b'version=2' in metadata and b'depends=osal_uipc' in metadata
        assert e.get_section_by_name('.gnu.linkonce.this_module')['sh_size']==actor_abi['kl_module_size']
        with (history/'module/a7m5_kikilog_memory.ko').open('rb') as old:
            assert ELFFile(old).get_section_by_name('.gnu.linkonce.this_module')['sh_size']==actor_abi['kl_module_size']
        undefined=sorted({s.name for s in e.get_section_by_name('.symtab').iter_symbols() if s.name and s['st_shndx']=='SHN_UNDEF'})
    kernel_exports={line.split('\t')[1] for line in (PREP/'Module.symvers').read_text().splitlines()}
    assert set(undefined)<=kernel_exports|exports,set(undefined)-kernel_exports-exports
    assert not any(x.startswith('Backup_') for x in undefined)
    catalog=dict(kernel_catalog)
    catalog.update({name:{'kind':'EXPORT_SYMBOL','namespace':'','provider':'osal_uipc','verified_section':'.rela__ksymtab','source_sha256':EXPECTED} for name in exports})
    save('v2-export-class-audit.json',{'all_ordinary':ordinary_dependencies(undefined,catalog),
        'symbols':{name:catalog.get(name) for name in undefined},'forbidden_gpl_symbols':gpl_v1,
        'proprietary_dependency':'osal_uipc','loader_taint_inheritance_expected':True,'vm_started':False})
    assert ordinary_dependencies(undefined,catalog), 'GPL-only or unclassified UND incompatible with proprietary dependency'
    assert not set(gpl_v1)&set(undefined)
    after={x:sha(PREP/x) for x in guarded};assert before==after
    assert sha(KO)==EXPECTED
    source_files=list(SRC.iterdir())+[test,policy_test]
    save('build-receipt.json',{'status':'host_and_cross_build_passed','version':2,'artifact':{'path':str(artifact.relative_to(ROOT)),'sha256':sha(artifact)},
       'ordinary_exports_only_verified':True,'v1_preservation_sha256':sha(history/'preservation.json'),
       'v29_guest_failure_retained':True,'actor_policy_host_verified':True,'actor_lifetime_policy':'reference-free current group leader scalar identity',
       'sources':{str(p.relative_to(ROOT)):sha(p) for p in source_files if p.is_file()},'undefined':undefined,
       'vermagic':VERMAGIC,'prepared_inputs':before,'prepared_unchanged':True,'modules_prepare_repeated':False,
       'native_export_identity_verified':True,'host_core_verified':True,'host_core_evidence':core_host_evidence,'owner_generation_pin_verified':False,
       'module_guest_loaded':False,'native_ingress_consumed':False,'native_notify_consumed':False,'original_ui_verified':False,'vm_started':False})
    print('KIKILOG_BUILD_PASS',artifact)
if __name__=='__main__':main()
