#!/usr/bin/env python3
"""Guarded offline M5 display control build. Never launches a VM or changes originals."""
import sys
sys.dont_write_bytecode = True
import argparse
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[3]
SRC = Path(__file__).resolve().parent
OUT = ROOT / 'runtime/research/display-control-impl'
SHARED = ROOT / 'runtime/research/bootstrap-kmod/ui-mode-resource/kernel-build'
KERNEL = SHARED.parent / 'official-source/linux-kernel'
VERMAGIC = '5.15.179-scel-rt84 SMP preempt_rt mod_unload aarch64'
OSAL = {'osal_reg_public','osal_msg_size','osal_get_msg_src','osal_set_msg_src',
        'osal_valloc_msg_wait','osal_snd_msg','osal_free_msg','osal_stat_msgq'}
EXPORTS = {'a7m5_display_control_send','a7m5_display_control_sync_send'}


def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
    return module


contract=load('display_control_fixed_contract',SRC/'evidence.py')
check,sha,save=contract.check,contract.sha,contract.save


def runner(out):
    logs=out/'logs'; logs.mkdir(parents=True,exist_ok=True)
    env={k:v for k,v in os.environ.items() if not k.startswith(('KBUILD_','KCONFIG_')) and k not in
         {'ARCH','CROSS_COMPILE','CC','CFLAGS','CPPFLAGS','LDFLAGS','KCFLAGS','MAKEFLAGS','MFLAGS','LLVM','LLVM_IAS'}}
    (out/'tmp').mkdir(exist_ok=True)
    env.update(LC_ALL='C',TMPDIR=str(out/'tmp'),PYTHONDONTWRITEBYTECODE='1')
    def run(label,command):
        command=[str(x) for x in command]
        stem=f'{len(list(logs.glob("*.json")))+1:03d}-{label}'
        r=subprocess.run(command,cwd=ROOT,env=env,capture_output=True,text=True,timeout=60)
        (logs/(stem+'.stdout')).write_text(r.stdout); (logs/(stem+'.stderr')).write_text(r.stderr)
        save(logs/(stem+'.json'),{'command':command,'returncode':r.returncode})
        print(label,r.returncode,flush=True); r.check_returncode(); return r.stdout
    return run


def host_checks(out,run):
    result={}
    for label,flags in [('O2',['-O2','-pedantic']),('asan-ubsan',['-O2','-g','-fsanitize=address,undefined',
                                                            '-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
        binary=out/('host-'+label)
        run(label+'-compile',['cc','-std=c11','-Wall','-Wextra','-Werror','-pthread',*flags,
                             SRC/'selfcheck.c',SRC/'core.c',SRC/'fields.c','-o',binary])
        text=run(label+'-test',[binary])
        check(text.startswith('DISPLAY_CONTROL_HOST_PASS '),'actual host result')
        result[label]={'result':json.loads(text.split(' ',1)[1]),'artifact_sha256':sha(binary)}
    save(out/'host-receipt.json',{'passed':True,'runs':result,'native_kernel_executed':False,'vm_started':False})
    return result


def module_exports(path):
    result={}
    with path.open('rb') as stream:
        elf=ELFFile(stream); symbols=elf.get_section_by_name('.symtab')
        for name,kind in [('.rela__ksymtab','EXPORT_SYMBOL'),('.rela__ksymtab_gpl','EXPORT_SYMBOL_GPL')]:
            section=elf.get_section_by_name(name)
            if section is None:
                continue
            records={}
            for rel in section.iter_relocations():
                records.setdefault(rel['r_offset']//12,{})[rel['r_offset']%12]=rel
            for index,record in records.items():
                check(set(record)=={0,4,8},'complete native export record')
                target=symbols.get_symbol(record[0]['r_info_sym'])
                strings=[]
                for offset in [4,8]:
                    rel=record[offset]; symbol=symbols.get_symbol(rel['r_info_sym'])
                    raw=elf.get_section(symbol['st_shndx']).data(); at=symbol['st_value']+rel['r_addend']
                    strings.append(raw[at:raw.index(b'\0',at)].decode())
                check(strings[0]==target.name,'export name identity')
                result[target.name]={'kind':kind,'namespace':strings[1],'provider':path.stem,'record':index}
    return result


def export_helpers():
    path=ROOT/'source/services/kikilog/build.py'
    receipt=json.loads((ROOT/'runtime/research/kikilog-build/build-receipt.json').read_text())
    check(sha(path)==receipt['sources'][str(path.relative_to(ROOT))],'readonly export helper content')
    return load('display_control_export_helper',path),receipt


def sources():
    paths=sorted(p for p in SRC.iterdir() if p.is_file())+[ROOT/'tests/test_display_control.py']
    return {str(p.relative_to(ROOT)):sha(p) for p in paths}


def build(out=OUT):
    out.mkdir(parents=True,exist_ok=True); run=runner(out)
    fixed=contract.collect(out)
    original_sources=sources()
    helper,previous=export_helpers(); guarded=previous['prepared_inputs']
    before={p:sha(SHARED/p) for p in guarded}
    check(before==guarded,'shared prepared content identity')
    try:
        host=host_checks(out,run)
        run('aarch64-core',['aarch64-linux-gnu-gcc','-std=c11','-O2','-Wall','-Wextra','-Werror','-Wframe-larger-than=2048',
                             '-c',SRC/'core.c','-o',out/'core.aarch64.o'])
        run('aarch64-fields',['aarch64-linux-gnu-gcc','-std=c11','-O2','-Wall','-Wextra','-Werror','-Wframe-larger-than=2048',
                             '-c',SRC/'fields.c','-o',out/'fields.aarch64.o'])
        native=module_exports(ROOT/contract.ASSETS[1][0])
        catalog,_,_=helper.kernel_export_catalog()
        check(OSAL<=native.keys() and helper.ordinary_dependencies(OSAL,native),'ordinary OSAL exports')
        catalog.update(native)
        prep=out/'kernel-build'
        if not prep.exists():
            shutil.copytree(SHARED,prep,symlinks=True)
        check({p:sha(prep/p) for p in guarded}==guarded,'private prepared content')
        module=out/'module'; module.mkdir(exist_ok=True)
        for source in SRC.iterdir():
            if source.name=='Makefile' or source.suffix in ('.c','.h') and source.name!='selfcheck.c':
                destination=module/source.name
                if not destination.exists() or destination.read_bytes()!=source.read_bytes():
                    shutil.copyfile(source,destination)
        header=['/* Generated from fixed exact M5 originals; no hash override parameters. */',
                'struct dc_asset { const char *path; u64 bytes; u8 digest[32]; };',
                'static const struct dc_asset dc_assets[]={']
        for relative,guest,digest in contract.ASSETS:
            values=','.join('0x'+digest[i:i+2] for i in range(0,64,2))
            header.append('    {"'+guest+'",'+str(fixed[relative]['bytes'])+'ULL,{'+values+'}},')
        header.append('};')
        (module/'assets_generated.h').write_text('\n'.join(header)+'\n')
        extra=out/'osal_uipc.symvers'
        extra.write_text(''.join('0x00000000\t'+name+'\tosal_uipc\tEXPORT_SYMBOL\t\n' for name in sorted(OSAL)))
        run('external-module',['make','-C',KERNEL,'O='+str(prep),'ARCH=arm64','CROSS_COMPILE=aarch64-linux-gnu-',
                               'M='+str(module),'KBUILD_EXTRA_SYMBOLS='+str(extra),'-j4','modules','actor_abi_probe.o'])
        actor=helper.object_constants(module/'actor_abi_probe.o')
        baseline=json.loads((ROOT/'runtime/research/cp-capid-build/actor-abi.json').read_text())['compiled_offsets']
        for name,value in actor.items():
            if name.startswith('dc_task_') or name=='dc_module_size':
                check(value==baseline[name.replace('dc_','cp_',1)],'matching actor ABI '+name)
        for name,value in {'dc_public_size':16,'dc_public_sync':8,'dc_queue_size':16}.items():
            check(actor[name]==value,name)
        save(out/'actor-abi.json',{'compiled_offsets':actor,'permanent_live_group_leader_pins_max':1,
                                  'saved_cookie_dereference':False,'queue_generation_pin':False,'native_executed':False})
        artifact=module/'a7m5_display_control.ko'
        with artifact.open('rb') as stream:
            elf=ELFFile(stream); check(elf['e_type']=='ET_REL' and elf['e_machine']=='EM_AARCH64','native module ELF')
            metadata=elf.get_section_by_name('.modinfo').data().split(b'\0')
            check(b'license=GPL' in metadata and b'version=6' in metadata and b'depends=osal_uipc' in metadata,'license/dependencies')
            check(('vermagic='+VERMAGIC).encode() in metadata and not elf.get_section_by_name('__versions'),'kernel version ABI')
            check(elf.get_section_by_name('.gnu.linkonce.this_module')['sh_size']==actor['dc_module_size'],'struct module ABI')
            symbols=list(elf.get_section_by_name('.symtab').iter_symbols())
            undefined=sorted({s.name for s in symbols if s.name and s['st_shndx']=='SHN_UNDEF'})
            check('cleanup_module' not in {s.name for s in symbols},'resident provider has no unload')
            check(not any('unreg' in n for n in undefined),'no public unregister race')
            sync=next(s for s in symbols if s.name=='a7m5_display_control_sync_send')
            raw=elf.get_section(sync['st_shndx']).data()[sync['st_value']:sync['st_value']+sync['st_size']]
            decoder=contract.Cs(contract.CS_ARCH_ARM64,contract.CS_MODE_LITTLE_ENDIAN)
            instructions=list(decoder.disasm(raw,0))
            check(len(instructions)==2 and [i.mnemonic for i in instructions]==['mov','ret'] and
                  instructions[0].op_str=='w0, #-0x400','borrowed sync must not inspect metadata or call another function')
            save(out/'native-entry-audit.json',{'borrowed_sync_raw_hex':raw.hex(),
                 'borrowed_sync_instructions':[i.mnemonic+' '+i.op_str for i in instructions],
                 'metadata_read':False,'request_free':False,'native_execution':False})
        own_exports=module_exports(artifact)
        check(set(own_exports)==EXPORTS and helper.ordinary_dependencies(EXPORTS,own_exports),'ordinary router target exports')
        ordinary=helper.ordinary_dependencies(undefined,catalog)
        save(out/'export-audit.json',{'all_ordinary':ordinary,'symbols':{n:catalog.get(n) for n in undefined},
                                    'provider_exports':own_exports,'license_export_bypass':False})
        check(ordinary,'unknown or GPL-only dependency')
        run('module-readelf',['readelf','-hW','-SW','-p','.modinfo','-sW',artifact])
        check(original_sources==sources(),'delegated sources changed while building')
        check({p:sha(prep/p) for p in guarded}==guarded,'private prepared inputs changed')
        result={'status':'host_and_cross_build_passed','profile':'display-control-ui-v1','commands':60,
                'module_version':6,'device_info_profile':{'name':'virtual-vdf-info-v1','default':'disabled',
                    'requires_explicit_geometry_and_aspect':True,'reply_bytes':18,
                    'aspects':{'0':'NONE','1':'4:3','2':'16:9','3':'3:2'},
                    'original_frame_geometry_verified':False,'factory_values':False,'ready_claim':False},
                'artifact':{'path':str(artifact.relative_to(ROOT)),'sha256':sha(artifact),'bytes':artifact.stat().st_size},
                'sources':original_sources,'fixed_assets':fixed,'prepared_inputs':guarded,'host':host,
                'undefined':undefined,'all_undefined_ordinary_exports':ordinary,'vermagic':VERMAGIC,
                'public_owner_default':False,'public_owner_registration_opt_in':True,
                'tc_control_slots':4,'tc_source_full_u32_readback':True,
                'physical_timecode_stepping_verified':False,'full_TC_clock_pipeline_verified':False,
                'router_exports':sorted(EXPORTS),'host_launch_content_gate_implemented':True,
                'native_kernel_executed':False,'module_loaded':False,'original_AP_consumed':False,
                'native_request_enqueue_verified':False,'native_reply_receive_free_verified':False,
                'queue_generation_pin':False,'physical_LCD_verified':False,'physical_HDMI_verified':False,
                'connected':False,'ready':False,'scanout_verified':False,'frames':0,'vm_started':False}
        save(out/'build-receipt.json',result)
        definitions=[
            ('0118',22,0,'3a7d8a8','panel selection0/1 stored/readback as fullu32; original policy byte20 allows0/1/2; no completion'),
            ('0119',28,12,'3a75a74','six reverse combinations'),
            ('011a',14,12,'3a73cd8;3a73e98','LCD and dim wire only'),
            ('015c',10,12,'3a75888','monitor LUT wire0..5'),
            ('0160',10,12,'3a75518','independent boot value2'),
            ('013f',10,0,'3a7524c','finite byte0/1 policy'),
            ('0155',10,0,'3a752c4','finite byte0/1 policy'),
            ('0142',24,0,'3a7533c','notification policy and original main qid'),
            ('011b',10,0,'3a75464','selector3 and size1..16'),
            ('015b',10,0,'3a755ac','finite byte0/1 policy'),
            ('0422',10,0,'3a7d0e4','original cold1 -> owned zero-extended u32; no completion'),
            ('0302',10,0,'3a78ce8','original constructor1 -> owned zero-extended u32; no completion'),
            ('0421',10,0,'3a7cf10','opaque input u8 -> owned u32; physical policies unverified'),
            ('041f',10,0,'3a7b9a0','input low byte -> owned u32; physical policies unverified'),
            ('0165',8,18,'3a75c74','readonly owned device geometry/aspect; explicit virtual source required'),
            ('0154',10,0,'3a74e7c','observed OSD mask7 -> owned fullu32/readback; no1154 reply; hardware apply unverified'),
            ('013a',10,12,'3a7434c','full input slope byte and original device selector0/1/2 -> owned fullu32/readback; physical application unverified'),
            ('0148',40,12,'3a51bf4','full32B observed YUV layout accepted only against same-generation configured panel geometry'),
            ('0500',10,12,'3a7ba18','owned async-notification gate1 and real1500 main-thread event; no physical ready claim'),
            ('0144',776,12,'original SendVDF_SetYuvLayoutOption','all24 typed32B records converted/validated/doublebuffered/readback; later physical apply unverified'),
            ('0162',10,12,'retained original AP request','two bounded bool bytes stored/readback; physical apply unverified'),
            ('014c',20,12,'retained original AP request','scalar2 plus zero tail stored/readback; physical apply unverified'),
            ('0172',10,12,'3a7c848','finder HDR mode0/1/0101 stored/readback; no physical finder pixels'),
            ('041d',10,12,'3a7b808','original payload byte zero-extended into ownedu32 and readback; original completion141d'),
            ('0143',10,12,'3a7451c','original normalized input==1 bool stored/readback; physical apply unverified'),
            ('0145',10,12,'3a72ca4;CP ae42fc8/b11583c','finite original u16 modes0/1 stored/readback in owned virtual configuration; completion1145 after commit preparation; physical apply unverified'),
            ('0301',12,12,'3a7eea8;CP ae42058/b115a3c','native zero path/mode/format tuple stored/readback as owned virtual configuration; original1301 result; physical apply unverified'),
            ('0170',10,12,'3a778e4;CP b11274a/b115ccc','original bool byte zero-extended to ownedu32/readback; original1170 result; physical apply unverified'),
            ('0110',10,12,'3a73618;CP b110e5e/b1133f8','original bool byte zero-extended to independent ownedu32/readback; original1110 result; physical apply unverified'),
            ('014e',16,12,'3a73ab0;CP b11560c','exact observed mask3/mode1/color tuple stored/readback; original114e result; physical color/plane apply unverified'),
            ('015d',10,12,'3a74a24;CP b1179cc/b1156de','observed mode0 stored/readback; original115d result; physical application unverified'),
            ('013e',8,12,'3a73844;CP b117218/b114d98','async YUV read-start unavailable resultffffffff; scoped80946xxx source only for this command; no read/ready success'),
        ]
        definitions.extend(('%04x'%c,n,12,'%x;CP%x'%(a,x),
                            ('original pure software setter: canonical byte/known banks, exact conditional preservation and readback; no physical apply' if c in {0x11f,0x120,0x164,0x111,0x15e,0x161,0x404,0x409,0x401,0x408,0x405,0x406,0x40a,0x41e,0x131,0x15a,0x128,0x169} else
                             'source-sized unsupported operation: owned failed resultffffffff and real reply/free; no configuration/physical apply claim'))
                           for c,n,a,b,x,y in contract.FAILED_DISPLAY_CONTRACTS)
        save(out/'capability-matrix.json',{'profile':result['profile'],'service_qid':'0x92840747',
             'rows':[{'command':c,'request_bytes':n,'reply_bytes':reply,'original_M5_caller':caller,
                      'behavior':behavior,'source_implemented':True,'host_verified':True,'cross_built':True,
                      'native_sender_enqueue_verified':False,'native_reply_receive_free_verified':False,
                      'original_AP_consumed':False} for c,n,reply,caller,behavior in definitions],
             'blocked':['EVF device2/auto brightness','unproven scalar values outside finite boot domain',
                        'geometry/layout/plane commands','queue lifetime and generation attestation',
                        'malicious arbitrary native-body allocation authentication','router and launch integration',
                        'native_AP_acceptance','connected/ready/physical_LCD/HDMI/scanout/frames'],
             'vm_started':False,'physical_LCD_verified':False,'physical_HDMI_verified':False,'frames':0})
        return result
    finally:
        unchanged={p:sha(SHARED/p) for p in guarded}==before
        originals=all(sha(ROOT/p)==v['sha256'] for p,v in fixed.items())
        save(out/'preservation.json',{'shared_prepared_inputs_unchanged':unchanged,
                                    'original_assets_unchanged':originals,'vm_started':False})
        check(unchanged and originals,'read-only inputs changed')


def launch_content(guest_root,kernel,out=OUT):
    receipt=json.loads((out/'build-receipt.json').read_text())
    check(receipt['status']=='host_and_cross_build_passed','candidate build passed')
    check(receipt['sources']==sources(),'current candidate source receipt')
    actual={}
    for relative,guest,digest in contract.ASSETS:
        path=guest_root/guest.lstrip('/')
        check(path.is_file() and not path.is_symlink() and sha(path)==digest,'actual launch asset '+str(path))
        check(path.stat().st_size==receipt['fixed_assets'][relative]['bytes'],'actual launch asset size')
        actual[str(path)]={'sha256':digest,'bytes':path.stat().st_size}
    check(kernel.is_file() and not kernel.is_symlink() and sha(kernel)==contract.ASSETS[0][2],'actual launch kernel')
    artifact=ROOT/receipt['artifact']['path']
    check(sha(artifact)==receipt['artifact']['sha256'],'candidate module content')
    result={'status':'launch_content_passed','files':actual,'kernel':str(kernel),'kernel_sha256':sha(kernel),
            'artifact':receipt['artifact'],'modules_loaded':False,'vm_started':False,
            'running_kernel_or_loaded_text_attested':False,'launch_wiring_implemented':False}
    save(out/'launch-content.json',result); return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify-launch-root',type=Path)
    parser.add_argument('--kernel',type=Path)
    args=parser.parse_args()
    try:
        if args.verify_launch_root:
            check(args.kernel is not None,'--kernel required')
            launch_content(args.verify_launch_root.resolve(),args.kernel.resolve())
            print('DISPLAY_CONTROL_LAUNCH_CONTENT_PASS'); return
        check(args.kernel is None,'--kernel only accompanies launch verification')
        result=build(); print('DISPLAY_CONTROL_BUILD_PASS',result['artifact']['sha256'])
    except Exception as exc:
        OUT.mkdir(parents=True,exist_ok=True)
        save(OUT/f'failure-{len(list(OUT.glob("failure-*.json")))+1:03d}.json',{'error':repr(exc),'vm_started':False})
        if not args.verify_launch_root:
            save(OUT/'build-receipt.json',{'status':'failed','error':repr(exc),'vm_started':False})
        raise


if __name__=='__main__':
    main()
