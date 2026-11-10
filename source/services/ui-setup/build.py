#!/usr/bin/env python3
"""Build UI setup from saved data contracts; host/compiler/export checks only, never a VM."""
import sys
sys.dont_write_bytecode = True
import hashlib
import importlib.util
import json
import shutil
from pathlib import Path
from elftools.elf.elffile import ELFFile

ROOT=Path(__file__).resolve().parents[3]
SRC=Path(__file__).resolve().parent
OUT=ROOT/'runtime/research/ui-setup-native-impl'
SHARED=ROOT/'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
KERNEL=SHARED.parent/'official-source/linux-kernel'
VERMAGIC='5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'
SAVED_CONTRACT=OUT/'original-contract.json'
SAVED_CONTRACT_SHA='3bcc004904b27d05191ba5076ab43930c74f1d06593c9518ee534153ed47e243'
LOCALE_CONTRACT=ROOT/'runtime/research/appfw-v43-backup-fault/fault-contract.json'
LOCALE_CONTRACT_SHA='d2037d1e030f7b56d80d5ed48402cc2ad04c8bdb8a5751d03be15c1290434975'
ASSETS={
 'runtime/imports/dev/vmlinux.bin':('/system/vmlinux.bin','b907775b223736b15350436cf06abcec33ef2579d57b4ab10493721657e293e3'),
 'runtime/original-usr/kmod/osal_uipc.ko':('/usr/kmod/osal_uipc.ko','0fcc08d7043599458a1c59ab850a44950ed7ed215c83ef071ef971293c6765f0'),
 'runtime/original-usr/kmod/udate.ko':('/usr/kmod/udate.ko','02e9cc4be2e08dde04fdfa6c89d77e5c1164d0eb60a5b71c4d9626cf2f7cb8b2'),
 'runtime/original-usr/lib/libosal_uipc.so':('/usr/lib/libosal_uipc.so','a50fbb0540ba093f2df266289aa13a3caec77323887e24eb74f634c42880977d'),
 'runtime/original-usr/lib/libosal_udate.so':('/usr/lib/libosal_udate.so','8517c64cc5f323c1c165d54e6285abfee56594a9ab23576ca5750bc58cebc82d'),
 'runtime/original-usr/lib/libbackup.so':('/usr/lib/libbackup.so','e3ad5d5525f695d8d6f5197eb5187374f8467f6a0dcd6718828d1cea2fda6252'),
 'runtime/original-usr/kmod/backup.ko':('/usr/kmod/backup.ko','52a73fbf05710e9598e2dfc92438a54b13f1941e30f2bd1f2cddcc1358a34cb0'),
 'runtime/original-usr/lib/appFw.so':('/usr/lib/appFw.so','23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472'),
 'runtime/original-usr/bin/im.elf':('/usr/bin/im.elf','722bf6ba4864ddbaa8e6455e9c60d7b412961568b9ce2654f7a680e483290d00'),
}
MEDIA_ASSETS={
 'runtime/original-usr/lib/libInfraMediaConfig.so':('/usr/lib/libInfraMediaConfig.so','b37f7be40559eea31661e04bf88aaa2323075cddb52364031c19c6d3bd923cbd'),
 'runtime/original-usr/lib/libInfraMediaDetect.so':('/usr/lib/libInfraMediaDetect.so','e9a70edd993bd93c96a680e8562c152e6a66d1ba463f1a84cb3dbd9eb9a96574'),
 'runtime/original-usr/lib/libMWF.so':('/usr/lib/libMWF.so','c35ce582483bb832932225ce8b69d4adbab3b8c3dc32a30667a5df849de4cd27'),
}
RM_ASSETS={
 'runtime/original-usr/kmod/mcmn_drv.ko':('/usr/kmod/mcmn_drv.ko','c9b5d18668b55080107dd48fc6aac60a4fa8c697efb5706c5df3523fb72e3156'),
 'runtime/original-usr/lib/libInfraMediaCommon.so':('/usr/lib/libInfraMediaCommon.so','8470f40d17fd1db022d8ff5ba38485a521df8a5dabe1ece4c940257ce78d1472'),
}
OSAL={'osal_reg_sync_msg_queue_cb','osal_stat_msgq','osal_msg_size','osal_get_msg_src',
      'osal_reg_msg_queue_cb','osal_valloc_msg_wait','osal_snd_msg','osal_free_msg','osal_set_msg_src'}

def sha(p):
    h=hashlib.sha256()
    with Path(p).open('rb') as f:
        for block in iter(lambda:f.read(1024*1024),b''):h.update(block)
    return h.hexdigest()

def save(path,data):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(json.dumps(data,indent=2)+'\n')

def check(ok,message):
    if not ok:raise ValueError(message)

def helper(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module

def original_contract(out):
    # Reuse the parent's closed ABI evidence. No instruction decoding or new binary survey.
    check(sha(SAVED_CONTRACT)==SAVED_CONTRACT_SHA,'saved original contract identity')
    contract=json.loads(SAVED_CONTRACT.read_text())
    fixed=contract['assets']
    check(set(fixed)==set(ASSETS),'saved original asset set')
    for relative,(guest,wanted) in ASSETS.items():
        p=ROOT/relative
        check(fixed[relative]=={'guest_path':guest,'sha256':wanted,'bytes':p.stat().st_size} and
              sha(p)==wanted,'original content '+relative)
    out.mkdir(parents=True,exist_ok=True)
    target=out/'original-contract.json'
    if target.resolve()!=SAVED_CONTRACT.resolve():shutil.copyfile(SAVED_CONTRACT,target)
    return fixed

def locale_assets(root=ROOT):
    check(sha(LOCALE_CONTRACT)==LOCALE_CONTRACT_SHA,'saved locale contract identity')
    contract=json.loads(LOCALE_CONTRACT.read_text())
    rows=contract['destinations']
    expected=set(range(0x010d008f,0x010d00b2))|{0x010d0189}
    check(len(rows)==36 and {int(r['id'],16) for r in rows}==expected,'exact locale destination set')
    check(all(r['bytes']==1 and r['valid_raw']==[1,2] and
              r['initial_raw_virtual_ui_english_v1']==(1 if int(r['id'],16)==0x010d008f else 2)
              for r in rows),'locale destination values')
    current=contract['current_language']
    check(current['id']=='0x02cf03ff' and current['bytes']==1 and current['initial_raw']==0,
          'English current language raw0')
    summer=next(r for r in contract['adjacent_startup'] if r['id']=='0x010d00bf')
    check(summer['bytes']==1 and summer['raw_to_model']=={'1':0,'2':1},'summer-name inverse enum')
    assets=contract['producer_contract']['assets'];fixed={}
    check(len(assets)==11,'eleven original English resources')
    for row in assets:
        relative=row['path'];p=root/relative
        check(relative.startswith('runtime/original-usr/share/app/') and
              Path(relative).name==relative.removeprefix('runtime/original-usr/share/app/') and
              relative not in fixed,'bounded unique locale resource path')
        check(p.is_file(),'missing locale resource '+relative)
        check(p.stat().st_size==row['bytes'],'locale resource size '+relative)
        check(sha(p)==row['sha256'],'locale resource hash '+relative)
        fixed[relative]={'guest_path':'/usr/'+relative.removeprefix('runtime/original-usr/'),
                         'bytes':row['bytes'],'sha256':row['sha256']}
    return fixed

def media_assets(root=ROOT):
    fixed={}
    for relative,(guest,wanted) in MEDIA_ASSETS.items():
        p=root/relative
        check(p.is_file() and sha(p)==wanted,'original media content '+relative)
        fixed[relative]={'guest_path':guest,'sha256':wanted,'bytes':p.stat().st_size}
    return fixed

def write_assets_header(path,fixed,locale,media=None):
    if media is None:media=media_assets()
    lines=['/* Generated metadata only; original resource bytes are never embedded. */',
           '/* locale contract SHA256: '+LOCALE_CONTRACT_SHA+' */',
           'struct setup_asset { const char *path; u64 bytes; u8 sha[32]; };']
    def octets(digest):return ','.join('0x'+digest[i:i+2] for i in range(0,64,2))
    rm={p:{'guest_path':guest,'bytes':(ROOT/p).stat().st_size,'sha256':wanted}
        for p,(guest,wanted) in RM_ASSETS.items()}
    for p,row in rm.items():check(sha(ROOT/p)==row['sha256'],'original RM identity '+p)
    for name,rows in [('setup_assets',fixed),('setup_locale_assets',locale),('setup_media_assets',media),('setup_rm_assets',rm)]:
        lines.append('static const struct setup_asset '+name+'[]={')
        for row in rows.values():
            lines.append('    {"'+row['guest_path']+'",'+str(row['bytes'])+'ULL,{'+octets(row['sha256'])+'}},')
        lines.append('};')
    im=fixed['runtime/original-usr/bin/im.elf']
    lines+=['static const u64 setup_im_bytes='+str(im['bytes'])+'ULL;',
            'static const u8 setup_im_sha[32]={'+octets(im['sha256'])+'};']
    path.parent.mkdir(parents=True,exist_ok=True);path.write_text('\n'.join(lines)+'\n')

def build(out=OUT):
    out=Path(out);out.mkdir(parents=True,exist_ok=True)
    fixed=original_contract(out);locale=locale_assets();media=media_assets()
    virtual=helper('ui_setup_input_helpers',ROOT/'source/services/virtual-input/build.py')
    exports_helper,receipt=virtual.load_helper()
    guarded=receipt['prepared_inputs']
    check({p:sha(SHARED/p) for p in guarded}==guarded,'shared prepared tree identity')
    inputs=[p for p in SRC.iterdir() if p.is_file()]+[ROOT/'source/bootstrap/ui-setup.c',
        ROOT/'source/bootstrap/ui-setup.h',*sorted((ROOT/'tests').glob('test_ui_setup*.py')),
        SAVED_CONTRACT,LOCALE_CONTRACT]
    source_hashes={str(p.relative_to(ROOT)):sha(p) for p in inputs}
    generated=out/'generated/assets_generated.h'
    write_assets_header(generated,fixed,locale,media)
    generated_hashes={str(generated.relative_to(ROOT)):sha(generated)}
    freeze={**source_hashes,**generated_hashes}
    save(out/'source-freeze.json',freeze)
    run=virtual.runner(out)
    try:
        host={}
        for label,flags in [('O2',['-O2']),('asan-ubsan',['-O2','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
            binary=out/('host-'+label)
            run(label+'-compile',['cc','-std=c11','-pedantic','-Wall','-Wextra','-Werror','-Wconversion','-Wshadow',*flags,'-I'+str(SRC),SRC/'native.c',ROOT/'source/bootstrap/ui-setup.c',SRC/'selfcheck.c','-o',binary])
            result=run(label+'-test',[binary]);check(result.startswith('UI_SETUP_NATIVE_HOST_PASS '),'host marker')
            host[label]={'output':result.strip(),'sha256':sha(binary)}
            binary=out/('device-host-'+label)
            run('device-'+label+'-compile',['cc','-std=gnu11','-Wall','-Wextra','-Werror',
                '-Wno-unused-parameter','-Wno-sign-compare','-pthread',*flags,'-I'+str(generated.parent),
                SRC/'device_selfcheck.c',SRC/'native.c',ROOT/'source/bootstrap/ui-setup.c','-o',binary])
            result=run('device-'+label+'-test',[binary])
            check(result.startswith('UI_SETUP_DEVICE_HOST_PASS '),'device host marker')
            host['device-'+label]={'output':result.strip(),'sha256':sha(binary)}
        catalog,_,_=exports_helper.kernel_export_catalog()
        osal=virtual.osal_exports();check(OSAL<=osal.keys(),'original ordinary OSAL exports')
        catalog.update(osal)
        prep=out/'kernel-build'
        if not prep.exists():shutil.copytree(SHARED,prep,symlinks=True)
        check({p:sha(prep/p) for p in guarded}==guarded,'private prepared inputs')
        module=out/'module';module.mkdir(exist_ok=True)
        for name in ['Makefile','device.c','native.c','abi.h','actor_abi_probe.c','rm-native.inc']:
            shutil.copyfile(SRC/name,module/name)
        for name in ['ui-setup.c','ui-setup.h']:shutil.copyfile(ROOT/'source/bootstrap'/name,module/name)
        shutil.copyfile(generated,module/generated.name)
        extra=out/'osal_uipc.symvers';extra.write_text(''.join('0x00000000\t'+n+'\tosal_uipc\tEXPORT_SYMBOL\t\n' for n in sorted(OSAL)))
        run('module',['make','-C',KERNEL,'O='+str(prep),'ARCH=arm64','CROSS_COMPILE=aarch64-linux-gnu-','M='+str(module),'KBUILD_EXTRA_SYMBOLS='+str(extra),'-j4','modules','actor_abi_probe.o'])
        actor=exports_helper.object_constants(module/'actor_abi_probe.o')
        base=json.loads((ROOT/'runtime/research/input-batch-impl/actor-abi.json').read_text())['compiled_offsets']
        for name,other in [('module_size','module_size'),('task_tgid','task_tgid'),('task_canary','task_canary'),('task_leader','task_leader'),('task_mm','task_mm'),('task_start','task_start'),('task_boot','task_boottime'),('task_exec','task_exec')]:
            check(actor['setup_'+name]==base['vp_'+other],'original actor/module layout '+name)
        check(actor['setup_task_pid']==0x440,'original current tid layout')
        check(actor['setup_request_bytes']==72 and actor['setup_queue_bytes']==16,'native structure sizes')
        artifact=module/'a7m5_ui_setup.ko'
        with artifact.open('rb') as f:
            e=ELFFile(f);check(e['e_machine']=='EM_AARCH64' and e['e_type']=='ET_REL','native module')
            metadata=e.get_section_by_name('.modinfo').data().split(b'\0')
            check(('vermagic='+VERMAGIC).encode() in metadata and b'depends=osal_uipc' in metadata and
                  b'license=GPL' in metadata and b'version=4' in metadata,'module metadata')
            check(not e.get_section_by_name('__versions'),'no forged symbol versions')
            symbols=list(e.get_section_by_name('.symtab').iter_symbols())
            undefined=sorted({s.name for s in symbols if s.name and s['st_shndx']=='SHN_UNDEF'})
            check('cleanup_module' not in {s.name for s in symbols} and not any('unreg' in n for n in undefined),'permanent no-unregister module')
            check(e.get_section_by_name('.gnu.linkonce.this_module')['sh_size']==actor['setup_module_size'],'struct module identity')
        check(exports_helper.ordinary_dependencies(undefined,catalog),'unknown/GPL-only dependency')
        check({'jiffies','jiffies64_to_msecs'}<=set(undefined),'real ordinary monotonic source')
        save(out/'export-audit.json',{'all_ordinary':True,'symbols':{n:catalog[n] for n in undefined},'vm_started':False})
        run('module-readelf',['readelf','-hW','-p','.modinfo','-sW',artifact])
        save(out/'actor-abi.json',actor)
        check(freeze=={p:sha(ROOT/p) for p in freeze},'sources/generated inputs changed during build')
        raw=bytes([1]+[2]*35+[0,1])
        result={'status':'host_and_cross_build_passed','profile':'ui-setup-functional-v1','clock':'virtual-clock-v1',
            'moduleVersion':4,'ioctlABI':1,'sourceFreeze':freeze,
            'artifact':{'path':str(artifact.relative_to(ROOT)),'sha256':sha(artifact),'bytes':artifact.stat().st_size},
            'sources':source_hashes,'generated_inputs':generated_hashes,'fixed_assets':fixed,'locale_assets':locale,
            'media_assets':media,'rm_assets':{p:{'guest_path':g,'sha256':h,'bytes':(ROOT/p).stat().st_size} for p,(g,h) in RM_ASSETS.items()},
            'empty_media':{'profile':'ui-media-empty-slots-v1','virtual':True,'not_Sony_data':True,
                           'RM_queue':'0x80d9016e','configured_slots':2,'native_consumed':False,
                           'filesystem_ready':False,'physical_media':False},
            'media':{'profile':'ui-media-simulated-v1','default':'disabled','logical_id':'7f4d0001',
                'logical_id_origin':'explicit virtual owner token, not Sony factory data','device_id':'e100',
                'logical_ids':['7f4d0001','7f4d0002'],'descriptor':'/nondev/simulate',
                'attribute_indices_by_slot':[[8,39],[9,39]],'RM_attributes_66_67_68':False,
                'source_revision':2,'role':'explicit independent virtual software Slot0/Slot1, not physical cards',
                'configured_slots':2,'config_slots_read':16,'config_bytes_per_slot':64,
                'NoCard_verified':False,'filesystem_or_physical_ready_verified':False},
            'locale':{'profile':'ui-locale-english-v1','default':'disabled','count':38,'with_guide_count':41,
                'summer_name_parameter_required':True,'summer_name_mapping':{'1':0,'2':1},
                'summer_name_selection':'explicit virtual logical0 selection; factory region/text labels unknown',
                'initial_order':['0x%08x'%i for i in [*range(0x010d008f,0x010d00b2),0x010d0189,0x02cf03ff,0x010d00bf]],
                'initial_raw_hex_summer1':raw.hex(),'initial_raw_sha256_summer1':hashlib.sha256(raw).hexdigest(),
                'initial_reads':0,'initial_writes':0,'initial_revision':0},
            'host':host,'prepared_inputs':guarded,'all_undefined_ordinary_exports':True,'undefined':undefined,'vermagic':VERMAGIC,
            'native_module_loaded':False,'native_callback_executed':False,'original_AP_consumed':False,
            'original_home_verified':False,'original_menu_verified':False,'WBI':False,'fullboot':False,
            'physical_RTC':False,'notify_dispatch':False,'original_bank_seed':False,'vm_started':False}
        save(out/'build-receipt.json',result);return result
    finally:
        unchanged={p:sha(SHARED/p) for p in guarded}==guarded
        originals=all(sha(ROOT/p)==r['sha256'] for p,r in {**fixed,**locale,**media}.items())
        save(out/'preservation.json',{'shared_prepared_unchanged':unchanged,'original_assets_unchanged':originals,'vm_started':False})
        check(unchanged and originals,'read-only inputs changed')

if __name__=='__main__':
    try:result=build()
    except Exception as exc:
        OUT.mkdir(parents=True,exist_ok=True)
        save(OUT/f'failure-{len(list(OUT.glob("failure-*.json")))+1:03d}.json',{'error':repr(exc),'vm_started':False})
        save(OUT/'build-receipt.json',{'status':'failed','error':repr(exc),'vm_started':False})
        raise
    print('UI_SETUP_NATIVE_BUILD_PASS',result['artifact']['sha256'])
