#!/usr/bin/env python3
"""Host verification and private cross-build only. Never launches QEMU or loads a module."""
import sys
sys.dont_write_bytecode=True
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
from elftools.elf.elffile import ELFFile

ROOT=Path(__file__).resolve().parents[3]
SRC=Path(__file__).resolve().parent
OUT=ROOT/'runtime/research/dmm-buddy-impl'
SHARED=ROOT/'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
PREP=OUT/'kernel-build'
KERNEL=SHARED.parent/'official-source/linux-kernel'
VERMAGIC='5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'
OSAL={'osal_msg_size','osal_get_msg_src','osal_set_msg_src','osal_valloc_msg_wait',
      'osal_snd_msg','osal_free_msg','osal_stat_msgq'}
EXPORTS={'a7m5_dmm_audio_'+name for name in ['send','sync_send','claim','read','write','release_unpublished','identity','transport']}
DDR_BEGIN=0x200000000
DDR_END=0x300000000
RESERVED=0x402000
ALLOCATOR_SOURCES={
    'init/initramfs.c':'8737f1f290c8fe35064777c79cfc7e88b468533b569da3912104e40dd91f9e2d',
    'mm/page_alloc.c':'27a11012f249552cf5a15c6bdeb7db233d956642b6c09484a608372879a6563b',
    'include/linux/mm.h':'ae55ab68d0a064b3709a8d9f03c192a14bb578314328b123a2dc9a7fa5235c0e',
    'include/linux/mmzone.h':'eb208cdecc91f3e202f96e4a1118f9e436c678fb8f3a17afccced841d75d574b',
    'arch/arm64/include/asm/memory.h':'337c1d7fec2c91dd16a3b6888dbb3002457931bbfa3f1363a434e55cbb04eea9',
    'kernel/resource.c':'113ef13a658167cfe7281b036d710225ca2ab5831022611b7381ed7c3ef7ee40',
    'include/linux/ioport.h':'bd9172f0b6730098177935898aa3f89cda8785800b06714955339c63415c00bd',
    'arch/arm64/kernel/setup.c':'be9f5ecd508e07d83f5d0e106ba7cd4539780ae7497b95f7f503860fed76a45c',
}
ALLOCATOR_APIS={
    'alloc_pages_exact':'EXPORT_SYMBOL','free_pages_exact':'EXPORT_SYMBOL','vm_get_page_prot':'EXPORT_SYMBOL',
    'iomem_resource':'EXPORT_SYMBOL','__request_region':'EXPORT_SYMBOL','__release_region':'EXPORT_SYMBOL',
    'request_resource':'EXPORT_SYMBOL','release_resource':'EXPORT_SYMBOL',
    'request_resource_conflict':None,'lookup_resource':None,'walk_system_ram_res':None,
    'insert_resource_conflict':None,'region_intersects':'EXPORT_SYMBOL_GPL',
    'walk_iomem_res_desc':'EXPORT_SYMBOL_GPL','page_is_ram':'EXPORT_SYMBOL_GPL',
    'insert_resource':'EXPORT_SYMBOL_GPL','remove_resource':'EXPORT_SYMBOL_GPL',
}


def check(value,message):
    if not value:
        raise ValueError(message)


def sha(path):
    h=hashlib.sha256()
    with Path(path).open('rb') as f:
        for block in iter(lambda:f.read(1024*1024),b''):
            h.update(block)
    return h.hexdigest()


def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def save(name,value):
    path=OUT/name
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(json.dumps(value,indent=2,ensure_ascii=False)+'\n')


def run(label,command):
    log=OUT/'logs'
    log.mkdir(parents=True,exist_ok=True)
    name=f'{len(list(log.glob("*.json")))+1:03d}-{label}'
    env={k:v for k,v in os.environ.items() if not k.startswith(('KBUILD_','KCONFIG_')) and k not in
         {'ARCH','CROSS_COMPILE','CC','CFLAGS','CPPFLAGS','LDFLAGS','KCFLAGS','MAKEFLAGS','MFLAGS','LLVM','LLVM_IAS'}}
    (OUT/'tmp').mkdir(exist_ok=True)
    env.update(LC_ALL='C',TMPDIR=str(OUT/'tmp'),PYTHONDONTWRITEBYTECODE='1')
    result=subprocess.run(command,cwd=ROOT,env=env,text=True,capture_output=True)
    (log/(name+'.stdout')).write_text(result.stdout)
    (log/(name+'.stderr')).write_text(result.stderr)
    save('logs/'+name+'.json',{'command':command,'returncode':result.returncode,'vm_started':False})
    print(label,result.returncode,flush=True)
    result.check_returncode()
    return result.stdout


def module_exports(path):
    with Path(path).open('rb') as f:
        elf=ELFFile(f)
        symbols=elf.get_section_by_name('.symtab')
        exports={}
        for section,kind in [('.rela__ksymtab','EXPORT_SYMBOL'),('.rela__ksymtab_gpl','EXPORT_SYMBOL_GPL')]:
            rels=elf.get_section_by_name(section)
            if not rels:
                continue
            for rel in rels.iter_relocations():
                if rel['r_offset']%12:
                    continue
                sym=symbols.get_symbol(rel['r_info_sym'])
                if sym.name:
                    exports[sym.name]={'kind':kind,'namespace':'','provider':Path(path).stem,'section':section}
        return exports


def allocator_contract(catalog):
    """Bind ordinary exact-pages APIs and order11 support to the original kernel."""
    sources={str((KERNEL/p).relative_to(ROOT)):sha(KERNEL/p) for p in ALLOCATOR_SOURCES}
    check(sources=={str((KERNEL/p).relative_to(ROOT)):digest for p,digest in ALLOCATOR_SOURCES.items()},
          'fixed original allocator source identity')
    exports={name:catalog.get(name) for name in ALLOCATOR_APIS}
    check({name:row['kind'] if row else None for name,row in exports.items()}==ALLOCATOR_APIS,
          'fixed original allocator export classes')
    check(all(not row['namespace'] for row in exports.values() if row),'allocator API namespace')
    config=(SHARED/'.config').read_text()
    for setting in ['# CONFIG_MEMORY_HOTPLUG is not set','CONFIG_ARM64_4K_PAGES=y',
                    'CONFIG_FORCE_MAX_ZONEORDER=12','# CONFIG_ZONE_DMA32 is not set']:
        check(setting in config,'allocator kernel config '+setting)
    return {'source_sha256':sources,'config_sha256':sha(SHARED/'.config'),'exports':exports,
            'memory_hotplug':False,'page_bytes':4096,'max_order':12,'required_order':11,
            'allocation_api':'alloc_pages_exact(DA_RESERVED, GFP_KERNEL | __GFP_ZERO)',
            'free_api':'free_pages_exact','owned_bytes':RESERVED,'fixed_pfn':False,
            'nested_claim_implemented':False,'system_ram_resource_claim':False,
            'former_initrd_range':'historical only; original free_initrd_mem returns pages before /init; current allocator/page checks decide ownership',
            'native_owned_pages_observed':False,'vm_started':False}


def snapshot(path):
    return {str(p.relative_to(path)):'symlink:'+os.readlink(p) if p.is_symlink() else sha(p)
            for p in sorted(path.rglob('*')) if p.is_file() or p.is_symlink()}


def host_checks():
    source_hashes={str((SRC/p).relative_to(ROOT)):sha(SRC/p) for p in ['core.c','core.h','dmm_audio_api.h','selfcheck.c']}
    previous=OUT/'host-receipt.json'
    if previous.exists():
        saved=json.loads(previous.read_text())
        if saved.get('passed') and saved.get('sources')==source_hashes and all(
                (OUT/('selfcheck-'+name)).is_file() and sha(OUT/('selfcheck-'+name))==row['binary_sha256']
                for name,row in saved['runs'].items()) and set(saved['runs'])=={'o2','asan-ubsan'}:
            print('host-checks: content-identical O2 and sanitizer evidence reused',flush=True)
            return saved['runs']
    results={}
    for name,flags in [('o2',['-O2','-pedantic']),
                       ('asan-ubsan',['-O2','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
        binary=OUT/('selfcheck-'+name)
        run(name+'-compile',['cc','-std=c11','-Wall','-Wextra','-Werror','-pthread',*flags,
                            str(SRC/'core.c'),str(SRC/'selfcheck.c'),'-o',str(binary)])
        text=run(name+'-test',[str(binary)])
        check(text.startswith('DMM_AUDIO_HOST_PASS '),'missing actual host selfcheck')
        results[name]={'result':json.loads(text.removeprefix('DMM_AUDIO_HOST_PASS ')),
                       'binary_sha256':sha(binary)}
    run('aarch64-core',['aarch64-linux-gnu-gcc','-std=c11','-O2','-Wall','-Wextra','-Werror',
                       '-c',str(SRC/'core.c'),'-o',str(OUT/'core.aarch64.o')])
    save('host-receipt.json',{'passed':True,'runs':results,'native_consumer_executed':False,'vm_started':False,
         'sources':source_hashes})
    return results


def original_cmdline():
    assets=load('audio_original_kemco',SRC/'assets.py')
    relative,digest=assets.KEMCO_ASSET
    check(sha(ROOT/relative)==digest,'original kemco content')
    return (ROOT/relative).read_text()


def reservation_ranges(text):
    """Parse every memrsv, including parent spans which begin below the audio pool."""
    check('\x00' not in text,'NUL cmdline')
    ranges=[]
    for token in text.split():
        if not token.startswith('memrsv='):
            continue
        match=re.fullmatch(r'memrsv=(0x[0-9a-fA-F]+)@(0x[0-9a-fA-F]+)(?::(uc|ex))?',token)
        check(match is not None,'unknown memrsv syntax')
        length,base=(int(n,16) for n in match.groups()[:2])
        check(length>0 and 0x200000000<=base<base+length<=0x300000000,'DDR reservation bounds')
        for old_base,old_end in ranges:
            check(not (base<old_end and old_base<base+length),'overlapping reservations')
        ranges.append((base,base+length))
    return ranges


def check_cmdline(text):
    """Validate launch reservations; the buddy allocator chooses its own actual base."""
    return reservation_ranges(text)


def verify_launch(root,kernel,dtb,assets):
    receipt=json.loads((OUT/'build-receipt.json').read_text())
    check(receipt['status']=='host_and_cross_build_passed' and receipt['module_version']==3 and
          receipt['bridge_abi']==3,'current ABI3 cross build required')
    check(sha(SHARED/'.config')==receipt['allocator_api_audit']['config_sha256'],'original allocator kernel config')
    for relative,digest in receipt['sources'].items():
        check(sha(ROOT/relative)==digest,'changed source '+relative)
    for relative,guest,digest in assets:
        path=root/guest.lstrip('/')
        check(path.is_file() and not path.is_symlink() and sha(path)==digest,'launch original '+guest)
    check(sha(kernel)==assets[-1][2],'actual launch kernel identity')
    artifact=ROOT/receipt['artifact']['path']
    check(artifact.is_file() and not artifact.is_symlink() and sha(artifact)==receipt['artifact']['sha256'] and
          artifact.stat().st_size==receipt['artifact']['bytes'],'audio module identity')
    with artifact.open('rb') as stream:
        metadata=ELFFile(stream).get_section_by_name('.modinfo').data().split(b'\0')
        check([v for v in metadata if v.startswith(b'version=')]==[b'version=3'],'actual audio module version3')
    deployed=root/'usr/kmod/a7m5_dmm_audio.ko'
    check(deployed.is_file() and not deployed.is_symlink() and
          deployed.stat().st_size==receipt['artifact']['bytes'] and sha(deployed)==receipt['artifact']['sha256'],
          'deployed audio module identity')
    dts=run('launch-dtb-decode',[str(ROOT/'runtime/tools/dtc'),'-I','dtb','-O','dts',str(dtb)])
    match=re.search(r'bootargs\s*=\s*"([^"\\]*)";',dts)
    check(len(re.findall(r'\bbootargs\s*=',dts))==1 and match is not None,'one literal bootargs property')
    initrd=[]
    for label in ['start','end']:
        cells=re.findall(r'\blinux,initrd-'+label+r'\s*=\s*<([^<>]+)>;',dts)
        check(len(cells)==1,'one 64-bit initrd '+label+' property required')
        words=cells[0].split()
        check(len(words)==2 and all(re.fullmatch(r'0x[0-9a-fA-F]+',word) and int(word,16)<1<<32
                                   for word in words),'64-bit initrd cells required')
        initrd.append((int(words[0],16)<<32)|int(words[1],16))
    check(0x200000000<=initrd[0]<initrd[1]<=0x300000000,'initrd DDR bounds')
    ranges=check_cmdline(match.group(1))
    check(re.search(r'model\s*=\s*"A7M5 isolated QEMU bring-up";',dts),'exact isolated DT model required')
    check(re.search(r'memory@200000000\s*\{[^}]*reg\s*=\s*<0x02 0x00 0x01 0x00>;',dts,re.S),
          'exact 4GiB mapped DDR node required')
    result={'passed':True,'module':receipt['artifact'],'kernel_sha256':sha(kernel),
         'dtb_sha256':sha(dtb),'reservation_ranges':ranges,'initrd_range':initrd,'guest_root':str(root),
         'native_allocation_query_implemented':True,'native_runtime_verified':False,'dma_verified':False,
         'owned_pages_checked':False,'actual_base_observed':False,'system_ram_resource_claim':False,
         'backing_model':'ordinary-owned-pages','ddr_range':[DDR_BEGIN,DDR_END],
         'running_machine_mapped_ram_checked':False,'vm_started':False}
    save('launch-content.json',result)
    return result


def build():
    assets=load('audio_assets',SRC/'assets.py')
    evidence=load('audio_evidence',SRC/'evidence.py').verify(assets.ASSETS,assets.P1_ASSET,assets.TRANSFER_ASSETS)
    kemco=original_cmdline()
    original_ranges=reservation_ranges(kemco)
    check(len(original_ranges)==18,'complete original kemco reservation list required')
    check_cmdline(kemco)
    evidence.update(original_kemco={'path':assets.KEMCO_ASSET[0],'sha256':assets.KEMCO_ASSET[1],
                                   'reservation_ranges':original_ranges,'reservation_count':len(original_ranges)},
                    functional_backing='ordinary-owned-pages',fixed_audio_reservation_required=False)
    save('evidence-validation.json',evidence)
    host=host_checks()
    helper_path=ROOT/'source/services/kikilog/build.py'
    inherited=json.loads((ROOT/'runtime/research/kikilog-build/build-receipt.json').read_text())
    check(sha(helper_path)==inherited['sources'][str(helper_path.relative_to(ROOT))],'read-only export helper identity')
    helper=load('audio_readonly_build_helpers',helper_path)
    catalog,_,_=helper.kernel_export_catalog()
    allocator_audit=allocator_contract(catalog)
    save('allocator-api-audit.json',allocator_audit)
    osal_path=ROOT/next(p for p,_,_ in assets.ASSETS if p.endswith('osal_uipc.ko'))
    osal=module_exports(osal_path)
    check(OSAL<=osal.keys() and all(osal[n]['kind']=='EXPORT_SYMBOL' for n in OSAL),'ordinary original OSAL exports')
    catalog.update(osal)
    guarded=inherited['prepared_inputs']
    check({p:sha(SHARED/p) for p in guarded}==guarded,'original prepared input identity')
    if not PREP.exists():
        shutil.copytree(SHARED,PREP,symlinks=True)
    check({p:sha(PREP/p) for p in guarded}==guarded,'private prepared input identity')
    config=(PREP/'.config').read_text()
    for setting in ['CONFIG_PREEMPT_RT=y','CONFIG_SMP=y','CONFIG_MODULE_UNLOAD=y',
                    '# CONFIG_MODVERSIONS is not set','# CONFIG_MODULE_SIG is not set']:
        check(setting in config,'prepared '+setting)
    module=OUT/'module'
    module.mkdir(exist_ok=True)
    for p in SRC.iterdir():
        if p.name in ['device.c','core.c','core.h','dmm_audio_api.h','native_abi.h','Makefile','actor_abi_probe.c']:
            target=module/p.name
            if not target.exists() or p.read_bytes()!=target.read_bytes():
                shutil.copyfile(p,target)
    generated=['/* Fixed original contents, not caller-supplied identity parameters. */',
               'struct da_asset { const char *guest; u64 bytes; u8 digest[32]; };',
               'static const struct da_asset da_assets[]={']
    for relative,guest,digest in assets.ASSETS:
        values=','.join('0x'+digest[i:i+2] for i in range(0,64,2))
        generated.append('    {"'+guest+'",'+str((ROOT/relative).stat().st_size)+'ULL,{'+values+'}},')
    generated.append('};')
    generated_text='\n'.join(generated)+'\n'
    generated_path=module/'assets_generated.h'
    if not generated_path.exists() or generated_path.read_text()!=generated_text:
        generated_path.write_text(generated_text)
    extra=OUT/'osal_uipc.symvers'
    extra.write_text(''.join('0x00000000\t'+n+'\tosal_uipc\tEXPORT_SYMBOL\t\n' for n in sorted(OSAL)))
    run('cross-module',['make','-C',str(KERNEL),'O='+str(PREP),'ARCH=arm64','CROSS_COMPILE=aarch64-linux-gnu-',
         'M='+str(module),'KBUILD_EXTRA_SYMBOLS='+str(extra),'-j4','modules','actor_abi_probe.o'])
    actor=helper.object_constants(module/'actor_abi_probe.o')
    previous=json.loads((ROOT/'runtime/research/cp-capid-build/actor-abi.json').read_text())['compiled_offsets']
    for name,value in actor.items():
        if name.startswith(('da_task_','da_module_','da_public_','da_queue_')):
            check(value==previous[name.replace('da_','cp_',1)],'original actor/public ABI '+name)
    check(actor['da_actor_size']==48 and actor['da_lease_size']==40 and actor['da_identity_size']==80,'typed lease/identity ABI')
    save('actor-abi.json',{'compiled_offsets':actor,'same_tgid_threads_allowed':True,
                         'saved_cookie_dereferenced':False,'native_execution':False})
    artifact=module/'a7m5_dmm_audio.ko'
    with artifact.open('rb') as f:
        elf=ELFFile(f)
        check(elf['e_machine']=='EM_AARCH64' and elf['e_type']=='ET_REL','real AArch64 kernel module')
        metadata=elf.get_section_by_name('.modinfo').data().split(b'\0')
        check(('vermagic='+VERMAGIC).encode() in metadata and
              [v for v in metadata if v.startswith(b'version=')]==[b'version=3'],'exact module metadata')
        check(b'license=GPL' in metadata and b'depends=osal_uipc' in metadata,'license and normal dependency')
        check(not elf.get_section_by_name('__versions'),'unexpected symbol versions')
        check(elf.get_section_by_name('.gnu.linkonce.this_module')['sh_size']==actor['da_module_size'],'struct module size')
        symbols=list(elf.get_section_by_name('.symtab').iter_symbols())
        undefined=sorted(s.name for s in symbols if s.name and s['st_shndx']=='SHN_UNDEF')
        check(not {'osal_reg_public','osal_unreg_public','ioremap','__ioremap','cleanup_module','vmap','vunmap',
                   'iomem_resource','__request_region','__release_region','request_resource','request_resource_conflict'}&
              {s.name for s in symbols},'fixed PFN, shadow mapping, public owner, IO DMA or unload bypass forbidden')
        check({'alloc_pages_exact','free_pages_exact','vm_get_page_prot'}<=set(undefined),'real ordinary owned-page imports')
    check(helper.ordinary_dependencies(undefined,catalog),'unknown or GPL-only undefined dependency')
    exports=module_exports(artifact)
    check(set(exports)==EXPORTS and all(r['kind']=='EXPORT_SYMBOL' for r in exports.values()),'eight ordinary typed/routing exports')
    save('export-class-audit.json',{'all_ordinary':True,'undefined':{n:catalog[n] for n in undefined},
         'exports':exports,'global_public_registration':False,'license_bypass':False})
    run('module-readelf',['readelf','-hW','-p','.modinfo','-sW',str(artifact)])
    sources={str(p.relative_to(ROOT)):sha(p) for p in sorted(SRC.iterdir()) if p.is_file()}
    for test in [ROOT/'tests/test_dmm_audio.py',ROOT/'tests/test_dmm_resource_claim.py']:
        if test.exists():
            sources[str(test.relative_to(ROOT))]=sha(test)
    receipt={'status':'host_and_cross_build_passed','model':'functional-audio-unit063a-v1',
        'artifact':{'path':str(artifact.relative_to(ROOT)),'sha256':sha(artifact),'bytes':artifact.stat().st_size},
        'sources':sources,'prepared_inputs':guarded,'host':host,'undefined':undefined,
        'allocator_api_audit':allocator_audit,'system_ram_resource_claim':False,
        'owned_pages_allocator_implemented':True,'native_init_stage_diagnostics_implemented':True,
        'native_init_stage_diagnostics_observed':False,
        'all_dependencies_ordinary_exports':True,'actor_abi_cross_built':True,'private_prepared_copy':True,
        'original_consumer_windows_verified':37,'native_CP_runtime_config_observed':False,
        'module_version':3,'bridge_abi':3,'native_allocation_query_implemented':True,
        'native_runtime_verified':False,'global_public_registration':False,'module_loaded':False,
        'native_kernel_message_delivery_executed':False,'native_AP_consumed':False,'vm_started':False,
        'physical_ASIC_verified':False,'codec_verified':False,'capture_verified':False,
        'dma_verified':False,'playback_verified':False,
        'future_transfer_blockers':['actual PCM16 L and write footprint within original AP extent',
                    'DMA bus mapping and actual asynchronous retirement',
                    'CP sound consumer address class and complete read footprint'],
        'native_raw40_observed':False,'fixed_audio_reservation_required':False,'whole_root21_owned':False,
        'backing_model':'ordinary-owned-pages','actual_base_observed':False,'owned_pages_native_verified':False,
        'original_root21':{'base':0x222000000,'bytes':0x10d00000,'end':0x232d00000},
        'functional_placement':{'base':'runtime allocator result','bytes':RESERVED,'ddr_range':[DDR_BEGIN,DDR_END]}}
    save('build-receipt.json',receipt)
    return receipt


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify-launch-root',type=Path)
    parser.add_argument('--kernel',type=Path)
    parser.add_argument('--dtb',type=Path)
    args=parser.parse_args()
    OUT.mkdir(parents=True,exist_ok=True)
    if args.verify_launch_root:
        check(args.kernel and args.dtb,'--kernel and --dtb required')
        assets=load('audio_launch_assets',SRC/'assets.py')
        verify_launch(args.verify_launch_root.resolve(),args.kernel.resolve(),args.dtb.resolve(),assets.ASSETS)
        print('DMM_AUDIO_LAUNCH_CONTENT_PASS native_runtime_verified=0 DMA=0')
        return
    check(not args.kernel and not args.dtb,'--kernel/--dtb only accompany launch content check')
    before=snapshot(SHARED)
    try:
        receipt=build()
    except Exception as exc:
        save(f'failure-{len(list(OUT.glob("failure-*.json")))+1:03d}.json',{'error':repr(exc),'vm_started':False})
        save('build-receipt.json',{'status':'failed','error':repr(exc),'vm_started':False})
        raise
    finally:
        after=snapshot(SHARED)
        save('preservation.json',{'shared_prepared_unchanged':before==after,'before':before,'after':after,'vm_started':False})
        check(before==after,'shared prepared kernel changed')
    print('DMM_AUDIO_BUILD_PASS',receipt['artifact']['sha256'],'native_allocation_query_implemented=1 native_runtime_verified=0 DMA=0')


if __name__=='__main__':
    main()
