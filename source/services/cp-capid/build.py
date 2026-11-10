#!/usr/bin/env python3
"""Host tests, guarded external-module build, or read-only launch content verification. No VM."""
import sys
sys.dont_write_bytecode = True
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
from elftools.elf.elffile import ELFFile

ROOT=Path(__file__).resolve().parents[3]
SRC=Path(__file__).resolve().parent
OUT=ROOT/'runtime/research/mp-cp7-impl/cp-capid-build'
MP_SRC=ROOT/'source/services/mp-model-sync'
MP_MODEL='virtual-ui-sparse-models-v1'
MP_KERNEL_EXPORTS={'kmalloc_order_trace'}
COLD_KERNEL_EXPORTS={'param_array_ops','param_ops_uint'}
SHARED=ROOT/'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
KERNEL=SHARED.parent/'official-source/linux-kernel'
PREP=OUT/'kernel-build'
STREAM=ROOT/'runtime/research/stream2-build'
AUDIO=ROOT/'runtime/research/dmm-buddy-impl'
AUDIO_SRC=ROOT/'source/services/dmm-audio'
AUDIO_EXPORTS={'a7m5_dmm_audio_identity','a7m5_dmm_audio_transport'}
AUDIO_MODEL='functional-audio-unit063a-v1'
DISPLAY=ROOT/'runtime/research/display-control-impl'
DISPLAY_SRC=ROOT/'source/services/display-control'
DISPLAY_EXPORTS={'a7m5_display_control_send','a7m5_display_control_sync_send'}
DISPLAY_MODEL='display-control-ui-v1'
DISPLAY_INFO_MODEL='virtual-vdf-info-v1'
IMAGING_MODEL='virtual-ui-imaging-config-v1'
CEC_MODEL='virtual-ui-cec-power-v1'
RELEASE_MODEL='virtual-ui-release-lock-accept-v1'
SELECTOR_MODEL='virtual-ui-selector4037-v1'
COLD_MODEL='virtual-cold-stage0-normal-v1'
COLD_WORDS=[2,1,2,0,1,0,0,0,0]
# Emulator-defined Info values, not Sony original/ready and not yet consumed.
DISPLAY_INFO_VALUES={'panel_width':640,'panel_height':480,'panel_aspect':1,
                     'evf_width':0,'evf_height':0,'evf_aspect':0}
VERMAGIC='5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'
LEASE_EXPORTS={'a7m5_stream2_cap_'+name for name in ['claim','read','write','publish','release']}
OSAL_EXPORTS={'osal_reg_public','osal_msg_size','osal_get_msg_src','osal_set_msg_src',
              'osal_valloc_msg_wait','osal_snd_msg','osal_free_msg','osal_stat_msgq'}


def check(condition,message):
    if not condition: raise ValueError(message)


def sha(path):
    digest=hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda:stream.read(1024*1024),b''): digest.update(block)
    return digest.hexdigest()


def save(name,data):
    (OUT/name).write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n')


def load_module(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
    return module


def module_exports(path):
    with path.open('rb') as f:
        e=ELFFile(f); result={}; symbols=e.get_section_by_name('.symtab')
        for section,kind in [('.rela__ksymtab','EXPORT_SYMBOL'),('.rela__ksymtab_gpl','EXPORT_SYMBOL_GPL')]:
            rels=e.get_section_by_name(section)
            if not rels: continue
            records={}
            for rel in rels.iter_relocations():
                records.setdefault(rel['r_offset']//12,{})[rel['r_offset']%12]=rel
            for index,record in records.items():
                check(set(record)=={0,4,8},'complete export record')
                target=symbols.get_symbol(record[0]['r_info_sym']); strings=[]
                for offset in (4,8):
                    rel=record[offset]; symbol=symbols.get_symbol(rel['r_info_sym'])
                    raw=e.get_section(symbol['st_shndx']).data(); at=symbol['st_value']+rel['r_addend']
                    strings.append(raw[at:raw.index(b'\0',at)].decode())
                check(strings[0]==target.name,'actual export name')
                result[target.name]={'kind':kind,'namespace':strings[1],'provider':path.stem,
                                     'section':section,'record':index,'address':target['st_value']}
        return result


def check_module_version(metadata):
    check([v for v in metadata if v.startswith(b'version=')]==[b'version=21'],'exact module version 21 required')


def inventory(path):
    return {str(p.relative_to(path)): 'symlink:'+os.readlink(p) if p.is_symlink() else sha(p)
            for p in sorted(path.rglob('*')) if p.is_file() or p.is_symlink()}


def audio_dependency():
    receipt=json.loads((AUDIO/'build-receipt.json').read_text())
    check(receipt['status']=='host_and_cross_build_passed' and receipt['module_version']==3 and
          receipt['bridge_abi']==3 and receipt['native_allocation_query_implemented'] and
          receipt['backing_model']=='ordinary-owned-pages','audio API v3 owned-pages build required')
    for relative,digest in receipt['sources'].items(): check(sha(ROOT/relative)==digest,'audio source '+relative)
    artifact=ROOT/receipt['artifact']['path']
    check(sha(artifact)==receipt['artifact']['sha256'],'audio module content')
    exports=module_exports(artifact)
    check(AUDIO_EXPORTS<=exports.keys() and all(exports[n]['kind']=='EXPORT_SYMBOL' and not exports[n]['namespace'] for n in AUDIO_EXPORTS),
          'ordinary audio bridge exports')
    with artifact.open('rb') as f:
        metadata=ELFFile(f).get_section_by_name('.modinfo').data().split(b'\0')
        check([v for v in metadata if v.startswith(b'version=')]==[b'version=3'],'audio compiled version3')
    return receipt,exports


def display_dependency():
    receipt=json.loads((DISPLAY/'build-receipt.json').read_text())
    check(receipt['status']=='host_and_cross_build_passed' and receipt['profile']==DISPLAY_MODEL,
          'display control build required')
    for relative,digest in receipt['sources'].items(): check(sha(ROOT/relative)==digest,'display source '+relative)
    artifact=ROOT/receipt['artifact']['path']
    check(sha(artifact)==receipt['artifact']['sha256'],'display module content')
    exports=module_exports(artifact)
    check(set(exports)==DISPLAY_EXPORTS and all(exports[n]['kind']=='EXPORT_SYMBOL' and not exports[n]['namespace'] for n in DISPLAY_EXPORTS),
          'two ordinary display router exports')
    with artifact.open('rb') as f:
        metadata=ELFFile(f).get_section_by_name('.modinfo').data().split(b'\0')
        check(b'version=6' in metadata,'display compiled version6')
    return receipt,exports


def display_info_parameters(display_profile,info_profile):
    check(info_profile in {'disabled',DISPLAY_INFO_MODEL},'exact display info profile required')
    if info_profile=='disabled': return {'info_profile':'disabled'}
    check(display_profile==DISPLAY_MODEL,'display info profile requires bound display profile')
    return {'info_profile':info_profile,**DISPLAY_INFO_VALUES}


def launch_content(guest_root,kernel,assets,dmm_audio_profile='disabled',dtb=None,
                   display_profile='disabled',display_generation=None,mp_profile='disabled',mp_boot_byte=-1,
                   display_info_profile='disabled',imaging_profile='disabled',
                   cec_profile='disabled',cec_initial_power=-1,release_profile='disabled',selector_profile='disabled',
                   cold_profile='disabled',cold_boot_words=None):
    receipt=json.loads((OUT/'build-receipt.json').read_text())
    check(receipt['status']=='host_and_cross_build_passed','candidate build did not pass')
    check(receipt.get('module_version')==21,'candidate receipt version 21 required')
    check(mp_profile in {'disabled',MP_MODEL},'exact MP profile required')
    if mp_profile==MP_MODEL:
        check(type(mp_boot_byte) is int and 0<=mp_boot_byte<=255,'explicit MP boot byte 0..255 required')
        check(dmm_audio_profile==AUDIO_MODEL and display_profile==DISPLAY_MODEL,
              'MP requires bound audio and display profiles plus disconnected-control-v1 HDMI')
    check(dmm_audio_profile in {'disabled',AUDIO_MODEL},'exact audio profile required')
    check(display_profile in {'disabled',DISPLAY_MODEL},'exact display profile required')
    check(imaging_profile in {'disabled',IMAGING_MODEL},'exact imaging profile required')
    if imaging_profile==IMAGING_MODEL:
        check(display_profile==DISPLAY_MODEL,'imaging profile requires bound display profile')
    check(cec_profile in {'disabled',CEC_MODEL},'exact CEC profile required')
    check(type(cec_initial_power) is int and cec_initial_power==(0 if cec_profile==CEC_MODEL else -1),
          'CEC enabled requires explicit initial power0; disabled requires-1')
    if cec_profile==CEC_MODEL:
        check(display_profile==DISPLAY_MODEL,'CEC profile requires bound display profile')
    check(release_profile in {'disabled',RELEASE_MODEL},'exact release acceptance profile required')
    if release_profile==RELEASE_MODEL:
        check(mp_profile==MP_MODEL and display_profile==DISPLAY_MODEL,
              'release acceptance profile requires bound no-frame MP and display profiles')
    cec_parameters={'cec_profile':cec_profile,'cec_initial_power':cec_initial_power}
    release_parameters={'release_profile':release_profile}
    check(selector_profile in {'disabled',SELECTOR_MODEL},'exact selector profile required')
    if selector_profile==SELECTOR_MODEL:
        check(release_profile==RELEASE_MODEL and mp_profile==MP_MODEL and display_profile==DISPLAY_MODEL,
              'selector profile requires bound release/no-frame MP/display profiles')
    selector_parameters={'selector_profile':selector_profile}
    check(cold_profile in {'disabled',COLD_MODEL},'exact cold profile required')
    check((type(cold_boot_words) is list and all(type(word) is int for word in cold_boot_words) and
           cold_boot_words==COLD_WORDS) if cold_profile==COLD_MODEL else cold_boot_words is None,
          'cold stage0 requires the exact shared explicit boot words; disabled takes no record')
    cold_parameters={'cold_profile':cold_profile}
    if cold_profile==COLD_MODEL:
        check(mp_profile==MP_MODEL,'cold profile requires the bound disconnected-control instance')
        cold_parameters['cold_boot_words']=cold_boot_words
    info_parameters=display_info_parameters(display_profile,display_info_profile)
    check(type(display_generation) is int and 0<display_generation<1<<64,'explicit display run generation required')
    audio_current,_=audio_dependency(); display_current,_=display_dependency()
    for label,current,directory in [('dmm_audio',audio_current,AUDIO),('display',display_current,DISPLAY)]:
        check(current['artifact']==receipt[label+'_artifact'] and
              sha(directory/'build-receipt.json')==receipt[label+'_receipt_sha256'],'bound '+label+' dependency changed')
    for relative,digest in receipt['sources'].items(): check(sha(ROOT/relative)==digest,'candidate source '+relative)
    with (ROOT/receipt['artifact']['path']).open('rb') as stream:
        check_module_version(ELFFile(stream).get_section_by_name('.modinfo').data().split(b'\0'))
    files={}
    if mp_profile==MP_MODEL:
        assets=[*assets,load_module('cp_launch_mp_assets',SRC/'assets.py').MP_ASSET]
    for _,guest,digest in assets:
        path=guest_root/guest.lstrip('/')
        check(path.is_file() and not path.is_symlink(),'missing/indirect asset '+str(path))
        check(sha(path)==digest,'launch root asset '+str(path))
        files[str(path)]={'sha256':digest,'bytes':path.stat().st_size}
    check(sha(kernel)==next(digest for _,guest,digest in assets if guest=='/system/vmlinux.bin'),'actual launch kernel file')
    for item in [receipt['artifact'],receipt['stream2_artifact'],receipt['dmm_audio_artifact'],receipt['display_artifact']]:
        path=ROOT/item['path']; check(sha(path)==item['sha256'],'candidate module identity '+str(path))
        files[str(path)]={'sha256':sha(path),'bytes':path.stat().st_size}
    for label,item,name in [('cp',receipt['artifact'],'a7m5_cp_capid.ko'),
                            ('audio',receipt['dmm_audio_artifact'],'a7m5_dmm_audio.ko'),
                            ('display',receipt['display_artifact'],'a7m5_display_control.ko')]:
        path=guest_root/'usr/kmod'/name
        check(path.is_file() and not path.is_symlink() and sha(path)==item['sha256'] and
              path.stat().st_size==(ROOT/item['path']).stat().st_size,'launch '+label+' module content')
        files[str(path)]={'sha256':sha(path),'bytes':path.stat().st_size}
    display_builder=load_module('cp_launch_display_build',DISPLAY_SRC/'build.py')
    display_content=display_builder.launch_content(guest_root,kernel)
    audio_content=None
    if dmm_audio_profile==AUDIO_MODEL:
        check(dtb is not None,'audio profile requires actual --dtb')
        current,_=audio_dependency()
        check(current['artifact']==receipt['dmm_audio_artifact'],'bound audio dependency changed')
        deployed=guest_root/'usr/kmod/a7m5_dmm_audio.ko'
        check(deployed.is_file() and not deployed.is_symlink() and sha(deployed)==current['artifact']['sha256'],
              'launch audio module content')
        audio_builder=load_module('cp_launch_audio_build',AUDIO_SRC/'build.py')
        audio_assets=load_module('cp_launch_audio_assets',AUDIO_SRC/'assets.py')
        audio_content=audio_builder.verify_launch(guest_root,kernel,dtb,audio_assets.ASSETS)
        files[str(deployed)]={'sha256':sha(deployed),'bytes':deployed.stat().st_size}
    result={'status':'content_preflight_passed','guest_root':str(guest_root),'kernel':str(kernel),
            'kernel_sha256':sha(kernel),'files':files,'vm_started':False,'modules_loaded':False,
            'dmm_audio_profile':dmm_audio_profile,'audio_content':audio_content,
            'display_profile':display_profile,'display_content':display_content,
            'mp_profile':mp_profile,'mp_boot_byte':mp_boot_byte,
            'mp_parameters':{'mp_profile':mp_profile,'mp_boot_byte':mp_boot_byte,
                             **({'hdmi_profile':'disconnected-control-v1'} if mp_profile==MP_MODEL else {})},
            'mp_runtime_asset_count':1 if mp_profile==MP_MODEL else 0,
            'mp_native_OSAL_verified':False,'mp_original_AP_consumed':False,
            'mp_AP_Normal_timers_consumed':False,'mp_CP_Normal2':False,'mp_final_screen_consumed':False,
            'display_parameters':{'ui_memory_only':1,'profile':DISPLAY_MODEL,'generation':display_generation,'public_owner':0},
            'display_info_parameters':info_parameters,
            'imaging_profile':imaging_profile,
            'imaging_parameters':{'imaging_profile':imaging_profile},
            'imaging_common_apply_completed':False,'imaging_acceptance_only':True,
            'imaging_404e_live_no_frame_inventory_required':True,
            'imaging_404e_original_CP_mode_verified':False,'imaging_404e_tracking_cancel_completed':False,
            'cec_parameters':cec_parameters,'cec_physical_communication_verified':False,
            'release_parameters':release_parameters,'release_acceptance_only':True,
            'release_resource_completion_verified':False,
            'cold_parameters':cold_parameters,'cold_reset_completed':False,
            'cold_physical_stage_timing_verified':False,'cold_original_AP_consumed':False,
            'selector_parameters':selector_parameters,'selector_4037_parameter_only':True,
            'selector_original_prestate_verified':False,'selector_tail_completed':False,
            'selector_downstream_token_applied':False,
            'required_load_order':['a7m5_dmm_audio','a7m5_display_control','a7m5_cp_capid'],
            'launch_integration_implemented':False,'running_kernel_or_loaded_module_attested':False}
    save('launch-content.json',result)
    return result


def build(assets,hdmi_assets,mp_asset):
    for name in ['logs','tmp','module']: (OUT/name).mkdir(parents=True,exist_ok=True)
    env={k:v for k,v in os.environ.items() if not k.startswith(('KBUILD_','KCONFIG_')) and k not in
         {'ARCH','CROSS_COMPILE','CC','CFLAGS','CPPFLAGS','LDFLAGS','KCFLAGS','MAKEFLAGS','MFLAGS','LLVM','LLVM_IAS'}}
    env.update(LC_ALL='C',TMPDIR=str(OUT/'tmp'),PYTHONDONTWRITEBYTECODE='1')
    def run(label,command):
        stem=f'{len(list((OUT/"logs").glob("*.json")))+1:03d}-{label}'
        r=subprocess.run(command,cwd=ROOT,env=env,text=True,capture_output=True)
        (OUT/'logs'/(stem+'.stdout')).write_text(r.stdout)
        (OUT/'logs'/(stem+'.stderr')).write_text(r.stderr)
        save('logs/'+stem+'.json',{'command':command,'returncode':r.returncode})
        print(label,r.returncode,flush=True); r.check_returncode(); return r.stdout
    fixed={}
    for relative,guest,digest in assets+hdmi_assets+[mp_asset]:
        path=ROOT/relative; check(sha(path)==digest,'original content '+relative)
        fixed[relative]={'guest_path':guest,'sha256':digest,'bytes':path.stat().st_size}
    save('asset-contract.json',{'assets':fixed,'runtime_asset_count':8,'host_content_asset_count':10,
         'mp_opt_in_runtime_asset_count':1,'mp_opt_in_host_content_asset_count':11,
         'runtime_policy':'original eight runtime files plus exact libMpApp only for MP opt-in; all eleven originals guarded at build',
         'runtime_file_hash_is_not_loaded_text_attestation':True,'vm_started':False})
    cp=(ROOT/'runtime/prepared/root/cp/cpapp-b.bin').read_bytes()
    for address,wanted in {0xaf73c6a:'7af3f4f1',0xb6ee074:'fef7c1fe',
                           0xb6ee080:'41f20c32',0xb6ee096:'85f485f4',
                           0xb6ece10:'2078',0xb6ece2c:'0f2e',0xb6ece30:'4846',
                           0xaf73c52:'79f3a9f4',0xb6ed5da:'84f88693',
                           0xb6ed65c:'d4f88803',0xb6f0d9c:'1023',
                           0xb6f0db4:'e860',0xb6f0dba:'c5e90141'}.items():
        check(cp[address-0xae00000:address-0xae00000+len(bytes.fromhex(wanted))].hex()==wanted,
              'original40a5 fifteen-slot notification reduction pin')
    audio_receipt,audio_exports=audio_dependency()
    display_receipt,display_exports=display_dependency()
    tests=[ROOT/'tests/cp-capid/test_service.c',SRC/'core.c',SRC/'cold_normal.c',SRC/'hdmi.c',SRC/'dmm_audio.c',SRC/'display_route.c',SRC/'imaging.c',SRC/'cec.c',
           SRC/'mp.c',SRC/'release_lock.c',SRC/'selector.c',MP_SRC/'core.c',MP_SRC/'control.c',MP_SRC/'no_frame.c',
           AUDIO_SRC/'core.c',DISPLAY_SRC/'core.c',DISPLAY_SRC/'fields.c',
           ROOT/'source/services/stream2/table_lease_core.c',ROOT/'source/services/stream2/core.c']
    source_inputs=[p for p in [*SRC.iterdir(),*MP_SRC.iterdir(),*tests,*sorted((ROOT/'tests/cp-capid').iterdir())] if p.is_file()]
    source_freeze={str(p.relative_to(ROOT)):sha(p) for p in source_inputs}
    host_sources={str(p.relative_to(ROOT)):sha(p) for p in [*tests,*sorted((ROOT/'tests/cp-capid').glob('*.h')),SRC/'core.h',SRC/'hdmi.h',
             SRC/'dmm_audio.h',SRC/'display_route.h',SRC/'imaging.h',SRC/'cec.h',SRC/'mp.h',SRC/'mp_state.h',SRC/'release_lock.h',SRC/'selector.h',SRC/'cold_normal.h',MP_SRC/'core.h',MP_SRC/'control.h',MP_SRC/'no_frame.h',
             ROOT/'tests/cp-capid/test_mp.c',DISPLAY_SRC/'core.h',AUDIO_SRC/'core.h',AUDIO_SRC/'dmm_audio_api.h',
             ROOT/'source/services/stream2/table_lease_core.h',ROOT/'source/services/stream2/table_lease.h',
             ROOT/'source/services/stream2/core.h']}
    previous_host=OUT/'host-receipt.json'
    cached=json.loads(previous_host.read_text()) if previous_host.exists() else {}
    reuse=cached.get('passed') and cached.get('source_hashes')==host_sources and set(cached.get('runs',{}))=={'host','sanitized'} and all(
        (OUT/('test-service-'+name)).is_file() and sha(OUT/('test-service-'+name))==row['artifact_sha256'] and
        (OUT/('test-mp-'+name)).is_file() and sha(OUT/('test-mp-'+name))==row.get('mp_artifact_sha256')
        for name,row in cached.get('runs',{}).items())
    results=cached['runs'] if reuse else {}
    if reuse: print('host-checks: content-identical O2 and sanitizer evidence reused',flush=True)
    else:
        for label,flags in [('host',['-O2','-pedantic']),
                            ('sanitized',['-O2','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
            binary=OUT/('test-service-'+label)
            run(label+'-compile',['cc','-std=c11','-Wall','-Wextra','-Werror','-pthread',*flags,
                '-I'+str(SRC),'-I'+str(SRC.parent),'-I'+str(AUDIO_SRC),*(str(p) for p in tests),'-o',str(binary)])
            text=run(label+'-test',[str(binary)])
            lines=[line for line in text.splitlines() if line.startswith(('CP_CAPID_HOST_PASS ','CP_IMAGING_4022_HOST_PASS '))]
            check(len(lines)==2 and lines[0].startswith('CP_IMAGING_4022_HOST_PASS ') and
                  lines[1].startswith('CP_CAPID_HOST_PASS '),'missing actual host/4022 test results')
            area_result=json.loads(lines[0].removeprefix('CP_IMAGING_4022_HOST_PASS '))
            check(area_result['actual_fields']==15 and area_result['initial_writes']==20 and
                  area_result['initial_readbacks']==20 and area_result['ap_wait_reply_verified'] is False and
                  area_result['rtos_event_executed'] is False and area_result['fc'] is False and
                  area_result['lcd'] is False,'4022 local-only acceptance ledger')
            text=lines[1]
            mp_binary=OUT/('test-mp-'+label)
            run(label+'-mp-compile',['cc','-std=c11','-Wall','-Wextra','-Werror','-pthread',*flags,
                '-I'+str(SRC),'-I'+str(SRC.parent),'-I'+str(AUDIO_SRC),
                str(ROOT/'tests/cp-capid/test_mp.c'),*(str(p) for p in tests[1:]),'-o',str(mp_binary)])
            mp_text=run(label+'-mp-test',[str(mp_binary)])
            check(mp_text.startswith('CP_MP_HOST_PASS '),'missing actual MP consumer result')
            results[label]={'result':json.loads(text.removeprefix('CP_CAPID_HOST_PASS ')),
                            'mp_result':json.loads(mp_text.removeprefix('CP_MP_HOST_PASS ')),
                            'mp_artifact_sha256':sha(mp_binary),
                            'artifact_sha256':sha(binary)}
        save('host-receipt.json',{'passed':True,'runs':results,'source_hashes':host_sources,'native_kernel_executed':False})
    stream_receipt=json.loads((STREAM/'build-receipt.json').read_text())
    check(stream_receipt['status']=='host_and_cross_build_passed' and stream_receipt['lease_api_version']==1,
          'real stream2 v1 lease build required')
    stream_metadata_changes={}
    linked_stream_inputs={'source/services/stream2/'+name for name in
        ['Makefile','device.c','core.c','core.h','table_lease.c','table_lease_core.c',
         'table_lease_core.h','table_lease.h','actor_abi_probe.c']}
    check(linked_stream_inputs<=stream_receipt['sources'].keys(),'missing linked stream2 source receipt')
    for relative,digest in stream_receipt['sources'].items():
        actual=sha(ROOT/relative)
        if relative in linked_stream_inputs:
            check(actual==digest,'stream2 receipt source '+relative)
        elif actual!=digest:
            stream_metadata_changes[relative]={'receipt_sha256':digest,'current_sha256':actual,
                                              'linked_into_provider':False,'source_receipt_verified':False}
    stream_artifact=ROOT/stream_receipt['artifact']['path']
    check(stream_receipt['artifact']['sha256']=='81248dd036673bee86dfc1db9cc9f9f2ff7437da059c70832f895c3cc52da91a',
          'handed-off stream2 v2 module SHA')
    check(sha(stream_artifact)==stream_receipt['artifact']['sha256'],'stream2 artifact identity')
    stream_exports=module_exports(stream_artifact)
    check(LEASE_EXPORTS<=stream_exports.keys(),'stream2 missing lease export')
    check(all(stream_exports[n]['kind']=='EXPORT_SYMBOL' for n in LEASE_EXPORTS),'stream2 GPL-only lease API')
    helpers_path=ROOT/'source/services/kikilog/build.py'
    previous=json.loads((ROOT/'runtime/research/kikilog-build/build-receipt.json').read_text())
    check(sha(helpers_path)==previous['sources'][str(helpers_path.relative_to(ROOT))],'readonly export helper identity')
    helpers=load_module('capid_readonly_export_helpers',helpers_path)
    kernel_catalog,raw,symbols=helpers.kernel_export_catalog()
    osal=ROOT/'runtime/original-usr/kmod/osal_uipc.ko'
    osal_exports=module_exports(osal)
    check(OSAL_EXPORTS<=osal_exports.keys(),'missing ordinary OSAL dependency')
    check(all(osal_exports[n]['kind']=='EXPORT_SYMBOL' for n in OSAL_EXPORTS),'OSAL export class')
    guarded=previous['prepared_inputs']
    check({p:sha(SHARED/p) for p in guarded}==guarded,'prepared input identity')
    if not PREP.exists(): shutil.copytree(SHARED,PREP,symlinks=True)
    check({p:sha(PREP/p) for p in guarded}==guarded,'private prepared input identity')
    config=(PREP/'.config').read_text()
    for setting in ['CONFIG_PREEMPT_RT=y','CONFIG_SMP=y','CONFIG_MODULE_UNLOAD=y',
                    '# CONFIG_MODVERSIONS is not set','# CONFIG_MODULE_SIG is not set']:
        check(setting in config,setting)
    module=OUT/'module'
    def stage_file(source,destination):
        if not destination.exists() or source.read_bytes()!=destination.read_bytes():
            shutil.copyfile(source,destination)
    for p in SRC.iterdir():
        if p.suffix in ('.c','.h') or p.name=='Makefile': stage_file(p,module/p.name)
    mp_stage=module/'mp-model-sync'; mp_stage.mkdir(exist_ok=True)
    for p in MP_SRC.iterdir():
        if p.suffix in ('.c','.h'): stage_file(p,mp_stage/p.name)
    header=ROOT/'source/services/stream2/table_lease.h'
    stage_file(header,module/'table_lease.h')
    stage_file(AUDIO_SRC/'dmm_audio_api.h',module/'dmm_audio_api.h')
    generated=['/* Generated from eight exact original content hashes; no runtime hash parameters. */',
               'struct cp_asset { const char *guest_path; u64 bytes; u8 digest[32]; };',
               'static const struct cp_asset cp_assets[]={']
    for relative,guest,digest in assets:
        values=','.join('0x'+digest[i:i+2] for i in range(0,64,2))
        generated.append('    {"'+guest+'",'+str(fixed[relative]['bytes'])+'ULL,{'+values+'}},')
    generated.append('};')
    relative,guest,digest=mp_asset
    values=','.join('0x'+digest[i:i+2] for i in range(0,64,2))
    generated.append('static const struct cp_asset cp_mp_asset={"'+guest+'",'+str(fixed[relative]['bytes'])+'ULL,{'+values+'}};')
    audio_item=audio_receipt['artifact']
    audio_digest=','.join('0x'+audio_item['sha256'][i:i+2] for i in range(0,64,2))
    generated.append('static const struct cp_asset cp_audio_module={"/usr/kmod/a7m5_dmm_audio.ko",'+
                     str((ROOT/audio_item['path']).stat().st_size)+'ULL,{'+audio_digest+'}};')
    display_item=display_receipt['artifact']
    display_digest=','.join('0x'+display_item['sha256'][i:i+2] for i in range(0,64,2))
    generated.append('static const struct cp_asset cp_display_module={"/usr/kmod/a7m5_display_control.ko",'+
                     str((ROOT/display_item['path']).stat().st_size)+'ULL,{'+display_digest+'}};')
    generated_path=module/'assets_generated.h'
    generated_text='\n'.join(generated)+'\n'
    if not generated_path.exists() or generated_path.read_text()!=generated_text:
        generated_path.write_text(generated_text)
    extra=OUT/'osal_uipc.symvers'
    extra.write_text(''.join('0x00000000\t'+n+'\tosal_uipc\tEXPORT_SYMBOL\t\n' for n in sorted(OSAL_EXPORTS)))
    stream_symvers=STREAM/'module/Module.symvers'
    check({line.split('\t')[1] for line in stream_symvers.read_text().splitlines()}==LEASE_EXPORTS,'real stream2 Module.symvers')
    stage_file(stream_symvers,OUT/'stream2.symvers')
    audio_symvers=AUDIO/'module/Module.symvers'
    check(AUDIO_EXPORTS<={line.split('\t')[1] for line in audio_symvers.read_text().splitlines()},'real audio Module.symvers')
    stage_file(audio_symvers,OUT/'dmm_audio.symvers')
    display_symvers=DISPLAY/'module/Module.symvers'
    check({line.split('\t')[1] for line in display_symvers.read_text().splitlines()}==DISPLAY_EXPORTS,'real display Module.symvers')
    stage_file(display_symvers,OUT/'display_control.symvers')
    command=['make','-C',str(KERNEL),'O='+str(PREP),'ARCH=arm64','CROSS_COMPILE=aarch64-linux-gnu-',
             'M='+str(module),'KBUILD_EXTRA_SYMBOLS='+str(extra)+' '+str(OUT/'stream2.symvers')+' '+str(OUT/'dmm_audio.symvers')+' '+str(OUT/'display_control.symvers'),'-j4']
    run('external-module',command+['modules','actor_abi_probe.o'])
    actor=helpers.object_constants(module/'actor_abi_probe.o')
    old_actor=json.loads((STREAM/'actor-abi.json').read_text())['compiled_offsets']
    for name,value in actor.items():
        if name.startswith('cp_task_'): check(value==old_actor[name.replace('cp_','s2_',1)],name)
    for name,value in {'cp_public_size':16,'cp_public_sync':8,'cp_lease_size':32,'cp_lease_generation':0,
                       'cp_lease_logical':8,'cp_lease_physical':16,'cp_lease_bytes':24,'cp_queue_size':16,
                       'cp_control_object_size':24,'cp_control_owner':0,'cp_control_generation':8,'cp_control_bytes':16,
                       'cp_control_manager_size':40,'cp_control_current':24,'cp_control_shared':32,
                       'cp_control_wrapper_parameter':24,'cp_control_parameter_selector':24,
                       'cp_control_shared_raw':32,'cp_control_adf_format':24,'cp_control_route_count':36}.items():
        check(actor[name]==value,name)
    audio_abi=json.loads((AUDIO/'actor-abi.json').read_text())['compiled_offsets']
    for name in ['identity','record','actor','lease']:
        check(actor['cp_audio_'+name+'_size']==audio_abi['da_'+name+'_size'],'shared audio ABI '+name)
    save('actor-abi.json',{'compiled_offsets':actor,'stream2_header_sha256':sha(header),
         'same_tgid_threads_allowed':True,'saved_cookie_dereference':False,'native_execution':False})
    artifact=module/'a7m5_cp_capid.ko'
    with artifact.open('rb') as stream:
        elf=ELFFile(stream)
        check(elf['e_type']=='ET_REL' and elf['e_machine']=='EM_AARCH64','candidate ELF')
        metadata=elf.get_section_by_name('.modinfo').data().split(b'\0')
        check(('vermagic='+VERMAGIC).encode() in metadata,'vermagic')
        check(b'license=GPL' in metadata,'unmodified source license')
        check_module_version(metadata)
        depends=next(v.decode().split('=',1)[1] for v in metadata if v.startswith(b'depends='))
        check(set(depends.split(','))=={'osal_uipc','a7m5_stream2_memory','a7m5_dmm_audio','a7m5_display_control'},'normal module dependencies')
        check(not elf.get_section_by_name('__versions'),'unexpected symbol versions')
        check(elf.get_section_by_name('.gnu.linkonce.this_module')['sh_size']==actor['cp_module_size'],'struct module size')
        syms=elf.get_section_by_name('.symtab')
        undefined=sorted(s.name for s in syms.iter_symbols() if s.name and s['st_shndx']=='SHN_UNDEF')
        check('cleanup_module' not in {s.name for s in syms.iter_symbols()},'unload entry forbidden')
        check('osal_unreg_public' not in undefined,'no unsafe unregistration')
    catalog={**kernel_catalog,**osal_exports,**stream_exports,**audio_exports,**display_exports}
    classified={n:catalog.get(n) for n in undefined}
    check(helpers.ordinary_dependencies(undefined,catalog),'GPL-only or unknown undefined symbol')
    check(not module_exports(artifact),'CP and MP expose no second public/export table')
    v2=json.loads((ROOT/'runtime/research/cp-capid-build/history/v2-6c8f26afe364/build/build-receipt.json').read_text())
    check(set(undefined)==set(v2['undefined'])|AUDIO_EXPORTS|DISPLAY_EXPORTS|MP_KERNEL_EXPORTS|COLD_KERNEL_EXPORTS,
          'only ordinary audio/display APIs, exact MP heap import and cold uint-array parameter imports added to CP baseline')
    # The resource provider must remain ordinary-only too, even when taint is inherited from OSAL.
    with stream_artifact.open('rb') as stream:
        syms=ELFFile(stream).get_section_by_name('.symtab')
        stream_undefined=[s.name for s in syms.iter_symbols() if s.name and s['st_shndx']=='SHN_UNDEF']
    check(helpers.ordinary_dependencies(stream_undefined,kernel_catalog),'stream2 GPL-only dependency')
    check(len(stream_undefined)==39,'unchanged stream2 39 ordinary dependencies')
    save('export-class-audit.json',{'all_ordinary':True,'symbols':classified,'stream2_all_ordinary':True,
         'proprietary_taint_inherited':True,'license_or_export_bypass':False})
    run('module-readelf',['readelf','-hW','-SW','-p','.modinfo','-sW',str(artifact)])
    check({p:sha(PREP/p) for p in guarded}==guarded,'private prepared files changed')
    native=json.loads((ROOT/'runtime/research/cp-public-interface/evidence.json').read_text())
    check(native['assets']['kernel']['sha256']==fixed[assets[5][0]]['sha256'],'native ABI source')
    save('native-contract.json',{'original_evidence_sha256':sha(ROOT/'runtime/research/cp-public-interface/evidence.json'),
         'public_slots':2,'signature':'int32(u32,void *kernel_body)',
         'queue_status':'four u32 queued/async/broadcast/sync; may create, not an owner pin',
         'metadata':{'header_bytes':24,'source_body_offset':-12,'size_body_offset':-8,'allocator_transport_prefix':40},
         'request_ownership':'receiver frees exactly once only after enqueue; failed inputs remain caller-owned and recorded',
         'live_pool_authentication_available':False,'native_runtime_executed':False,
         'original_windows':{n:native['windows'][n] for n in ['kernel:send','kernel:sync_send','kernel:metadata','kernel:free','kernel:ioctl_send']}})
    check({str(p.relative_to(ROOT)):sha(p) for p in source_inputs}==source_freeze,
          'source changed during host/cross validation')
    result={'status':'host_and_cross_build_passed','model':'cp-capid-native-empty-ring-v1','module_version':21,
        'mp_profile_default':'disabled','mp_profile_opt_in':MP_MODEL,'mp_boot_byte_default':-1,
        'mp_boot_byte_required_when_enabled':True,'mp_reply_bytes':55,'mp_registered_models':[7,10,11,12],
        'mp_unregistered_models':[2,3,4,5,8,9,13,14],'mp_internal_enqueued':False,'mp_direct_consumer_implemented':True,
        'mp_control_initial_state':1,'mp_control_boot0_post_op3_state':4,
        'mp_opt_in_runtime_asset_count':1,'mp_opt_in_host_content_asset_count':11,
        'mp_native_OSAL_verified':False,'mp_original_AP_consumed':False,'mp_AP_Normal_timers_consumed':False,
        'mp_CP_Normal2':False,'mp_final_screen_consumed':False,'mp_capture_ready':False,
        'mp_heap_kernel_imports_added':sorted(MP_KERNEL_EXPORTS),
        'display_profile_default':'disabled','display_profile_opt_in':DISPLAY_MODEL,
        'display_artifact':display_receipt['artifact'],'display_receipt_sha256':sha(DISPLAY/'build-receipt.json'),
        'display_lock_policy':'frontdoor before CP metadata/mutex/transaction; independent display trylock/reentry',
        'required_load_order':['a7m5_dmm_audio','a7m5_display_control','a7m5_cp_capid'],
        'display_native_AP_consumed':False,'physical_LCD_verified':False,'display_frames_verified':False,
        'imaging_profile_default':'disabled','imaging_profile_opt_in':IMAGING_MODEL,
        'imaging_401c_zero_delta_parameter_implemented':True,
        'imaging_401c_accumulator_initial_value_verified':False,'imaging_401c_post_handler_event_executed':False,
        'imaging_404e_bounded_work_submission_implemented':True,
        'imaging_404e_original_CP_mode_verified':False,'imaging_404e_tracking_cancel_completed':False,
        'imaging_4043_logical_byte_implemented':True,'imaging_4043_original_prestate_verified':False,
        'imaging_4043_downstream_APPLY_verified':False,
        'imaging_409c_modulo256_counter_implemented':True,'imaging_409c_original_prestate_verified':False,
        'imaging_409c_physical_zoom_applied':False,
        'release_on0_bounded_acceptance_implemented':True,
        'release_40a5_virtual_inventory':{'slots':15,'initial_active':0,'known_mask':0x7fff,
            'origin':'explicit new virtual owner; not Sony idle or constructor inference',
            'activation_supported':False,'reply_produced':False,'original_AP_consumed':False},
        'imaging_4070_bounded_callback_submission_implemented':True,'imaging_4070_original_callback_executed':False,
        'imaging_4028_local_mode_refresh_implemented':True,'imaging_4028_original_state_verified':False,
        'imaging_4028_original_ring_used':False,
        'cec_profile_default':'disabled','cec_profile_opt_in':CEC_MODEL,'cec_initial_power_default':-1,
        'cec_physical_communication_verified':False,
        'release_403e_virtual_request_stage':{'control_ids':[0,4,1,6,7,8],
            'source':0x80020002,'request_bytes':12,'reply_bytes':16,
            'protocol_status':0xf000,'protocol_mask_constant':0xffffffff,
            'arbiter_tail_completed':False,'cold_deferred_reset_completed':False,
            'physical_CP_inventory_verified':False,'original_AP_consumed':False},
        'release_profile_default':'disabled','release_profile_opt_in':RELEASE_MODEL,
        'release_acceptance_only':True,'release_resource_completion_verified':False,
        'cold_profile_default':'disabled','cold_profile_opt_in':COLD_MODEL,
        'cold_reset_completed':False,'cold_original_AP_consumed':False,
        'cold_physical_stage_timing_verified':False,
        'selector_profile_default':'disabled','selector_profile_opt_in':SELECTOR_MODEL,
        'selector_4037_bounded_parameter_implemented':True,'selector_original_prestate_verified':False,
        'selector_tail_completed':False,'selector_downstream_token_applied':False,
        'imaging_4022_local_af_fields_implemented':True,
        'imaging_4022_original_prestate_verified':False,'imaging_4022_original_event_or_checker_executed':False,
        'imaging_4022_downstream_AF_applied':False,
        'imaging_4023_local_setter_implemented':True,
        'imaging_4023_original_prestate_verified':False,'imaging_4023_downstream_AF_applied':False,
        'hdmi_tc_output_parameter_implemented':True,'hdmi_tc_active_output_verified':False,
        'dmm_audio_profile_default':'disabled','dmm_audio_profile_opt_in':AUDIO_MODEL,'dmm_audio_bridge_abi':3,
        'dmm_audio_artifact':audio_receipt['artifact'],'dmm_audio_receipt_sha256':sha(AUDIO/'build-receipt.json'),
        'native_audio_allocation_query_implemented':True,'audio_DMA_verified':False,'audio_codec_verified':False,'audio_playback_verified':False,
        'hdmi_profile_default':'capid-only','hdmi_profile_opt_in':'disconnected-control-v1',
        'runtime_asset_count':8,'host_content_asset_count':10,
        'native_CP_hdmi_constructor_executed':False,'native_CP_hdmi_binder_executed':False,
        'physical_HDMI_verified':False,'HDMI_frames_verified':False,
        'artifact':{'path':str(artifact.relative_to(ROOT)),'sha256':sha(artifact),'bytes':artifact.stat().st_size},
        'stream2_artifact':stream_receipt['artifact'],'stream2_receipt_sha256':sha(STREAM/'build-receipt.json'),
        'stream2_nonlinked_metadata_changes':stream_metadata_changes,
        'stream2_full_source_receipt_current':not stream_metadata_changes,
        'sources':source_freeze,'source_freeze_verified':True,
        'asset_contract':fixed,'prepared_inputs':guarded,'undefined':undefined,'vermagic':VERMAGIC,
        'all_undefined_ordinary_exports':True,'host_verified':True,'actor_abi_cross_built':True,
        'private_prepared_copy':True,'modules_prepare_repeated':False,'table_offset_has_default':False,
        'module_loaded':False,'vm_started':False,'runtime_asset_hashes_executed':False,
        'kernel_message_delivery_verified':False,'original_AP_consumed':False,'AP_teardown_verified':False,
        'physical_ASIC_verified':False,'capture_verified':False}
    save('build-receipt.json',result)
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify-launch-root',type=Path)
    parser.add_argument('--kernel',type=Path)
    parser.add_argument('--dtb',type=Path)
    parser.add_argument('--dmm-audio-profile',choices=['disabled',AUDIO_MODEL],default='disabled')
    parser.add_argument('--display-profile',choices=['disabled',DISPLAY_MODEL],default='disabled')
    parser.add_argument('--display-info-profile',choices=['disabled',DISPLAY_INFO_MODEL],default='disabled')
    parser.add_argument('--display-generation',type=lambda text:int(text,0))
    parser.add_argument('--mp-profile',choices=['disabled',MP_MODEL],default='disabled')
    parser.add_argument('--mp-boot-byte',type=lambda text:int(text,0),default=-1)
    parser.add_argument('--imaging-profile',choices=['disabled',IMAGING_MODEL],default='disabled')
    parser.add_argument('--cec-profile',choices=['disabled',CEC_MODEL],default='disabled')
    parser.add_argument('--cec-initial-power',type=lambda text:int(text,0),default=-1)
    parser.add_argument('--release-profile',choices=['disabled',RELEASE_MODEL],default='disabled')
    parser.add_argument('--selector-profile',choices=['disabled',SELECTOR_MODEL],default='disabled')
    parser.add_argument('--cold-profile',choices=['disabled',COLD_MODEL],default='disabled')
    parser.add_argument('--cold-boot-words',type=lambda text:[int(part,0) for part in text.split(',')])
    args=parser.parse_args()
    OUT.mkdir(parents=True,exist_ok=True)
    contracts=load_module('capid_fixed_assets',SRC/'assets.py')
    assets=contracts.ASSETS
    hdmi_assets=contracts.HDMI_ABI_ASSETS
    check(len(assets)==8 and len(hdmi_assets)==2,'eight runtime plus two host ABI assets required')
    if args.verify_launch_root:
        check(args.kernel is not None,'--kernel is required for launch verification')
        launch_content(args.verify_launch_root.resolve(),args.kernel.resolve(),assets+hdmi_assets,
                       args.dmm_audio_profile,args.dtb.resolve() if args.dtb else None,
                       args.display_profile,args.display_generation,args.mp_profile,args.mp_boot_byte,
                       args.display_info_profile,args.imaging_profile,args.cec_profile,args.cec_initial_power,
                       args.release_profile,args.selector_profile,args.cold_profile,args.cold_boot_words)
        print('CP_CAPID_LAUNCH_CONTENT_PASS'); return
    check(args.kernel is None and args.dtb is None and args.dmm_audio_profile=='disabled' and
          args.display_profile=='disabled' and args.display_info_profile=='disabled' and args.display_generation is None and
          args.mp_profile=='disabled' and args.mp_boot_byte==-1 and args.imaging_profile=='disabled' and
          args.cec_profile=='disabled' and args.cec_initial_power==-1 and args.release_profile=='disabled' and
          args.selector_profile=='disabled' and args.cold_profile=='disabled' and args.cold_boot_words is None,
          'launch inputs/profiles/generation only accompany --verify-launch-root')
    before=inventory(SHARED)
    try:
        result=build(assets,hdmi_assets,contracts.MP_ASSET)
    except Exception as exc:
        number=len(list(OUT.glob('failure-*.json')))+1
        save(f'failure-{number:03d}.json',{'error':repr(exc),'vm_started':False})
        save('build-receipt.json',{'status':'failed','error':repr(exc),'vm_started':False})
        raise
    finally:
        after=inventory(SHARED)
        save('preservation.json',{'shared_prepared_unchanged':before==after,'before':before,'after':after,'vm_started':False})
        check(before==after,'shared prepared tree changed')
    print('CP_CAPID_BUILD_PASS',result['artifact']['sha256'])


if __name__=='__main__': main()
