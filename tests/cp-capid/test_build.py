#!/usr/bin/env python3
"""Compiled public owner and three-module launch gates; host fixtures only, no VM."""
import sys
sys.dont_write_bytecode=True
import hashlib
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from elftools.elf.elffile import ELFFile
ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'runtime/research/mp-cp7-impl/cp-capid-build'
def check(ok,message):
    if not ok: raise ValueError(message)
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def main():
    receipt=json.loads((OUT/'build-receipt.json').read_text())
    check(receipt['status']=='host_and_cross_build_passed' and receipt['module_version']==21,'v21 build receipt')
    check(receipt['runtime_asset_count']==8 and receipt['host_content_asset_count']==10 and len(receipt['asset_contract'])==11,'base eight/ten plus MP asset gates')
    for path,digest in receipt['sources'].items(): check(sha(ROOT/path)==digest,'source '+path)
    for path,item in receipt['asset_contract'].items(): check(sha(ROOT/path)==item['sha256'],'original '+path)
    artifact=ROOT/receipt['artifact']['path']; check(sha(artifact)==receipt['artifact']['sha256'],'module content')
    with artifact.open('rb') as stream:
        elf=ELFFile(stream); symbols=elf.get_section_by_name('.symtab')
        metadata=elf.get_section_by_name('.modinfo').data().split(b'\0')
        check([v for v in metadata if v.startswith(b'version=')]==[b'version=21'],'exact compiled version')
        for name in ['display_profile','dmm_audio_profile','mp_profile','imaging_profile','cec_profile','release_profile','selector_profile']:
            check((name+':charp').encode() in b'\0'.join(metadata),'explicit profile '+name)
        generated=(OUT/'module/assets_generated.h').read_text()
        originals=generated.split('static const struct cp_asset cp_assets[]={',1)[1].split('};',1)[0]
        check(originals.count('ULL,{')==8 and '/usr/lib/appFw.so' not in originals and
              '/usr/lib/dataflowInfraFramework.so' not in originals,'unchanged original runtime eight')
        check(b'mp_boot_byte:int' in b'\0'.join(metadata),'explicit boot byte parameter')
        strings=b'\0'.join(s.data() for s in elf.iter_sections() if s.name.startswith('.rodata'))
        for field in [b'queue_rc=%d',b'queue_native_rc=%d',b'queue_valid=%u',b'queue_raw=%*phN',
                      b'queue_words=%u/%u/%u/%u',b'mp_last_queue_native_rc=%d',b'mp_failure_queue_native_rc=%d',
                      b'mp_last_queue_valid=%u',b'mp_failure_queue_valid=%u',b'mp_queue_shape_only=1 mp_queue_owner_pin_verified=0']:
            check(field in strings,'compiled MP queue diagnostic '+field.decode())
        for field in [b'M5_IMAGING_401c ',b'imaging_401c_accumulator_known=%u',
                      b'imaging_401c_event_pending=%u original_CP_event_executed=0',
                      b'M5_IMAGING_404e ',b'imaging_tracking_work12=%*phN',
                      b'original_internal_OSAL_executed=0 original_CP_mode_verified=0',
                      b'M5_IMAGING_4043 ',b'imaging_4043_logical_byte=%u',b'original_CP_prestate_verified=0',
                      b'M5_IMAGING_409c ',b'imaging_direct_zoom_origin=%#x',b'physical_zoom_applied=0',
                      b'M5_IMAGING_4070 ',b'M5_IMAGING_4028 ',b'original_callback_executed=0 original_1010_notification_sent=0',
                      b'imaging_parameter_mode_origin=%#x',b'M5_SELECTOR_4037 ',b'imaging_4022_origin=%#x',b'M5_IMAGING_4023 ',b'state_804=%#x value_89c=%#x ',
                      b'imaging_params=local imaging_params_slots=',b'hdmi_generic_count=%u hdmi_generic_writes=%llu ',
                      b'original_CP_prestate=unknown original_event_executed=0 physical_AF_applied=0',
                      b'selector_tail_pending=%u',b'original_prestate=unknown downstream_token_applied=0']:
            check(field in strings,'compiled401c known and pending diagnostic '+field.decode())
        check('cp_mp_asset' in generated and '/usr/lib/libMpApp.so' in generated,'fixed MP runtime hash')
        check('cp_audio_module' in generated and 'cp_display_module' in generated,'both bound static supplier hashes')
        names={s.name:s for s in symbols.iter_symbols() if s.name}
        for name in ['cp_mp_dispatch','mps_encode_snapshot','mpc_consume_op3','mps_no_frame_read']:
            check(names[name]['st_shndx']!='SHN_UNDEF','same module MP function '+name)
        check(not elf.get_section_by_name('__ksymtab') and not elf.get_section_by_name('__ksymtab_gpl'),'no new export table')
        table=names['public_ops']; check(table['st_size']==16,'only two public slots')
        section=elf.get_section(table['st_shndx']); rels=elf.get_section_by_name('.rela'+section.name); actual={}
        for r in rels.iter_relocations():
            if table['st_value']<=r['r_offset']<table['st_value']+16:
                sym=symbols.get_symbol(r['r_info_sym']); check(r['r_info_type']==257,'public relocation class')
                actual[r['r_offset']-table['st_value']]=(sym['st_shndx'],sym['st_value']+r['r_addend'])
        for offset,name in [(0,'async_send'),(8,'sync_send')]:
            check(actual[offset]==(names[name]['st_shndx'],names[name]['st_value']),name)
        check('cleanup_module' not in names and 'osal_unreg_public' not in names,'no teardown bypass')
        for name in ['a7m5_display_control_send','a7m5_display_control_sync_send',
                     'a7m5_dmm_audio_identity','a7m5_dmm_audio_transport']:
            check(names[name]['st_shndx']=='SHN_UNDEF','normal static import '+name)
    spec=importlib.util.spec_from_file_location('cp_build_under_test',ROOT/'source/services/cp-capid/build.py')
    builder=importlib.util.module_from_spec(spec); spec.loader.exec_module(builder)
    builder.check_module_version(metadata); builder.check_module_version([b'version=21'])
    for bad in [[],[b'version=20'],[b'version=210'],[b'version=21',b'version=3']]:
        try: builder.check_module_version(bad)
        except ValueError: pass
        else: raise ValueError('wrong/ambiguous compiled version admitted')
    audio,_=builder.audio_dependency(); display,exports=builder.display_dependency()
    check(audio['artifact']==receipt['dmm_audio_artifact'] and display['artifact']==receipt['display_artifact'],'bound supplier identities')
    check(set(exports)==builder.DISPLAY_EXPORTS,'exact two display exports')
    check(receipt['hdmi_tc_output_parameter_implemented'] is True and
          receipt['hdmi_tc_active_output_verified'] is False,'TC scalar configuration is not active output proof')
    check(receipt['dmm_audio_profile_default']==receipt['display_profile_default']==receipt['imaging_profile_default']==receipt['cec_profile_default']=='disabled','default profiles reject')
    check(receipt['release_profile_default']=='disabled' and receipt['release_profile_opt_in']==builder.RELEASE_MODEL and
          receipt['release_acceptance_only'] is True and receipt['release_resource_completion_verified'] is False,
          'release acceptance is opt-in and never resource completion')
    check(receipt['stream2_artifact']['sha256']=='81248dd036673bee86dfc1db9cc9f9f2ff7437da059c70832f895c3cc52da91a','original stream2 candidate')
    # Source guard and namespace rejection use isolated receipt fixtures; supplier files remain read-only.
    negatives=[]; command=[sys.executable,str(ROOT/'source/services/cp-capid/build.py'),'--verify-launch-root']
    with tempfile.TemporaryDirectory(prefix='display-combined-launch-',dir=OUT) as directory:
        root=Path(directory); originals={}
        for src,item in receipt['asset_contract'].items():
            p=root/item['guest_path'].lstrip('/'); p.parent.mkdir(parents=True,exist_ok=True); shutil.copyfile(ROOT/src,p)
            originals[item['guest_path']]=ROOT/src
        audio_assets=builder.load_module('audio_fixture_assets',builder.AUDIO_SRC/'assets.py')
        for src,guest,digest in audio_assets.ASSETS:
            p=root/guest.lstrip('/')
            if not p.exists(): p.parent.mkdir(parents=True,exist_ok=True); shutil.copyfile(ROOT/src,p)
            check(sha(p)==digest,'fixture asset '+guest)
        modules=[('cp','a7m5_cp_capid.ko',receipt['artifact']),('audio','a7m5_dmm_audio.ko',audio['artifact']),
                 ('display','a7m5_display_control.ko',display['artifact'])]
        for _,name,item in modules: shutil.copyfile(ROOT/item['path'],root/'usr/kmod'/name)
        dts=root/'fixture.dts'; dtb=root/'fixture.dtb'
        audio_builder=builder.load_module('audio_fixture_build',builder.AUDIO_SRC/'build.py')
        kemco=audio_builder.original_cmdline()
        check(len(audio_builder.reservation_ranges(kemco))==18,'all original kemco reservations')
        bootargs=' '.join(kemco.split())
        template='/dts-v1/; / { model = "A7M5 isolated QEMU bring-up"; #address-cells = <2>; #size-cells = <2>; memory@200000000 { device_type = "memory"; reg = <2 0 1 0>; }; chosen { linux,initrd-start = /bits/ 64 <INITRD_START>; linux,initrd-end = /bits/ 64 <INITRD_END>; bootargs = "BOOTARGS"; }; };'
        def dtb_for(args,initrd=(0x208000000,0x20b000000)):
            dts.write_text(template.replace('BOOTARGS',args).replace('INITRD_START',hex(initrd[0])).replace('INITRD_END',hex(initrd[1])))
            subprocess.run([str(ROOT/'runtime/tools/dtc'),'-I','dts','-O','dtb','-o',str(dtb),str(dts)],check=True,capture_output=True)
        dtb_for(bootargs)
        common=[str(root),'--kernel',str(ROOT/'runtime/imports/dev/vmlinux.bin'),'--display-generation','23']
        enabled=common+['--dmm-audio-profile',builder.AUDIO_MODEL,'--display-profile',builder.DISPLAY_MODEL,'--dtb',str(dtb)]
        def run(label,args,expected=None):
            r=subprocess.run(command+args,cwd=ROOT,text=True,capture_output=True)
            (OUT/(label+'.stdout')).write_text(r.stdout); (OUT/(label+'.stderr')).write_text(r.stderr)
            if expected is None: check(r.returncode==0,'positive '+label+': '+r.stderr)
            else:
                check(r.returncode!=0 and expected in r.stderr,'negative '+label+': '+r.stderr)
                negatives.append({'case':label,'returncode':r.returncode,'reason':expected})
        positives=[('disabled',common),('audio',common+['--dmm-audio-profile',builder.AUDIO_MODEL,'--dtb',str(dtb)]),
                   ('both',enabled),('display',common+['--display-profile',builder.DISPLAY_MODEL,
                   '--display-info-profile',builder.DISPLAY_INFO_MODEL,'--imaging-profile',builder.IMAGING_MODEL,
                   '--cec-profile',builder.CEC_MODEL,'--cec-initial-power','0'])]
        mp_enabled=enabled+['--mp-profile',builder.MP_MODEL,'--mp-boot-byte','0','--release-profile',builder.RELEASE_MODEL]
        for label,args in positives:
            run('positive-combined-'+label,args)
            expected_imaging=builder.IMAGING_MODEL if label=='display' else 'disabled'
            launch_now=json.loads((OUT/'launch-content.json').read_text())
            check(launch_now['imaging_parameters']=={'imaging_profile':expected_imaging},'exact imaging parameters '+label)
            check(launch_now['release_parameters']=={'release_profile':'disabled'},
                  'release acceptance stays disabled by default '+label)
            check(launch_now['selector_parameters']=={'selector_profile':'disabled'},'selector stays disabled by default '+label)
            check(launch_now['cec_parameters']=={'cec_profile':builder.CEC_MODEL if label=='display' else 'disabled',
                  'cec_initial_power':0 if label=='display' else -1},'exact CEC initialization parameters '+label)
            check(launch_now['imaging_profile']==expected_imaging and
                  launch_now['imaging_common_apply_completed'] is False and launch_now['imaging_acceptance_only'] is True,
                  'imaging metadata '+label)
        info_launch=json.loads((OUT/'launch-content.json').read_text())
        check(info_launch['display_info_parameters']=={'info_profile':builder.DISPLAY_INFO_MODEL,'panel_width':640,
              'panel_height':480,'panel_aspect':1,'evf_width':0,'evf_height':0,'evf_aspect':0},
              'exact emulator virtual-vdf Info parameters')
        run('positive-combined-mp',mp_enabled)
        mp_launch=json.loads((OUT/'launch-content.json').read_text())
        check(mp_launch['mp_parameters']=={'mp_profile':builder.MP_MODEL,'mp_boot_byte':0,'hdmi_profile':'disconnected-control-v1'},'exact MP parameters')
        check(mp_launch['display_info_parameters']=={'info_profile':'disabled'},'MP keeps display info disabled by default')
        check(mp_launch['imaging_parameters']=={'imaging_profile':'disabled'},'MP keeps imaging disabled by default')
        check(mp_launch['release_parameters']=={'release_profile':builder.RELEASE_MODEL},'exact release acceptance parameters')
        check(mp_launch['release_acceptance_only'] is True and mp_launch['release_resource_completion_verified'] is False,
              'release acceptance is not resource completion')
        check(mp_launch['selector_parameters']=={'selector_profile':'disabled'},'selector opt-in is independent of release')
        run('positive-combined-selector',mp_enabled+['--selector-profile',builder.SELECTOR_MODEL])
        selector_launch=json.loads((OUT/'launch-content.json').read_text())
        check(selector_launch['selector_parameters']=={'selector_profile':builder.SELECTOR_MODEL} and
              selector_launch['selector_4037_parameter_only'] is True and
              selector_launch['selector_original_prestate_verified'] is False and
              selector_launch['selector_tail_completed'] is False and
              selector_launch['selector_downstream_token_applied'] is False,'selector finite local fields and incomplete tail')
        run('negative-selector-name',mp_enabled+['--selector-profile','bogus-selector-v1'],'invalid choice')
        run('negative-selector-without-release',enabled+['--mp-profile',builder.MP_MODEL,'--mp-boot-byte','0',
            '--selector-profile',builder.SELECTOR_MODEL],'selector profile requires bound release/no-frame MP/display profiles')
        for label,byte in [('missing',None),('negative','-1'),('overflow','256')]:
            args=enabled+['--mp-profile',builder.MP_MODEL]+([] if byte is None else ['--mp-boot-byte',byte])
            run('negative-mp-boot-'+label,args,'explicit MP boot byte 0..255 required')
        run('negative-release-name',common+['--release-profile','bogus-release-v1'],'invalid choice')
        run('negative-release-without-mp',enabled+['--release-profile',builder.RELEASE_MODEL],
            'release acceptance profile requires bound no-frame MP and display profiles')
        run('negative-mp-unbound-resources',common+['--mp-profile',builder.MP_MODEL,'--mp-boot-byte','0'],
            'MP requires bound audio and display profiles')
        for guest in ['/cp/cpapp-b.bin','/usr/lib/appFw.so','/usr/lib/dataflowInfraFramework.so']:
            p=root/guest.lstrip('/')
            with p.open('r+b') as f: first=f.read(1); f.seek(0); f.write(bytes([first[0]^1]))
            run('negative-'+p.name,common,'launch root asset'); shutil.copyfile(originals[guest],p)
        p=root/'usr/lib/libMpApp.so'
        with p.open('r+b') as f: first=f.read(1); f.seek(0); f.write(bytes([first[0]^1]))
        run('negative-mp-original',mp_enabled,'launch root asset')
        run('positive-mp-disabled-without-mp-identity',common)
        shutil.copyfile(originals['/usr/lib/libMpApp.so'],p)
        # All three installed modules are necessary even with both business profiles disabled.
        for label,name,item in modules:
            p=root/'usr/kmod'/name
            with p.open('r+b') as f: first=f.read(1); f.seek(0); f.write(bytes([first[0]^1]))
            run('negative-combined-'+label,common,'launch '+label+' module content'); shutil.copyfile(ROOT/item['path'],p)
        run('negative-generation-missing',common[:-2],'explicit display run generation required')
        run('negative-generation-zero',common[:-1]+['0'],'explicit display run generation required')
        run('negative-generation-overflow',common[:-1]+[str(1<<64)],'explicit display run generation required')
        run('negative-display-info-name',common+['--display-profile',builder.DISPLAY_MODEL,
            '--display-info-profile','bogus-info-v1'],'invalid choice')
        run('negative-display-info-without-display',common+['--display-info-profile',builder.DISPLAY_INFO_MODEL],
            'display info profile requires bound display profile')
        run('negative-imaging-name',common+['--display-profile',builder.DISPLAY_MODEL,
            '--imaging-profile','bogus-imaging-v1'],'invalid choice')
        run('negative-imaging-without-display',common+['--imaging-profile',builder.IMAGING_MODEL],
            'imaging profile requires bound display profile')
        run('negative-CEC-name',common+['--cec-profile','bogus-cec-v1'],'invalid choice')
        run('negative-CEC-without-display',common+['--cec-profile',builder.CEC_MODEL,'--cec-initial-power','0'],
            'CEC profile requires bound display profile')
        for name,initial in [('missing',None),('enabled-one','1'),('enabled-negative','-1')]:
            run('negative-CEC-initial-'+name,common+['--display-profile',builder.DISPLAY_MODEL,
                '--cec-profile',builder.CEC_MODEL]+([] if initial is None else ['--cec-initial-power',initial]),
                'CEC enabled requires explicit initial power0')
        run('negative-CEC-disabled-with-initial',common+['--cec-initial-power','0'],
            'CEC enabled requires explicit initial power0')
        for label,args,expected in [
                ('audio-overlap',bootargs+' memrsv=0x1000@0x214201000:uc','overlapping reservations'),
                ('bad-reservation','memrsv=broken','unknown memrsv syntax')]:
            dtb_for(args); run('negative-'+label,enabled,expected)
        dtb_for(bootargs,(0x300000000,0x300001000))
        run('negative-audio-initrd-outside-ddr',enabled,'initrd DDR bounds')
        dtb_for('console=ttyS0',(0x224000000,0x224402000))
        run('positive-no-fixed-audio-placement',enabled)
        dtb_for(bootargs)
        original_display=builder.DISPLAY
        fake=root/'dependency-receipt'; fake.mkdir()
        fake_source=fake/'source.c'; fake_source.write_bytes(b'one')
        changed=dict(display); changed['sources']={str(fake_source.relative_to(ROOT)):sha(fake_source)}
        (fake/'build-receipt.json').write_text(json.dumps(changed)); fake_source.write_bytes(b'two')
        builder.DISPLAY=fake
        try:
            try: builder.display_dependency()
            except ValueError as exc: check('display source' in str(exc),'source guard failure'); negatives.append({'case':'changed-display-source','reason':str(exc)})
            else: raise ValueError('changed dependency source admitted')
        finally: builder.DISPLAY=original_display
        original_exports=builder.module_exports
        def bad_exports(path):
            values=original_exports(path)
            if path==ROOT/display['artifact']['path']: values[next(iter(values))]['namespace']='unimported'
            return values
        builder.module_exports=bad_exports
        try:
            try: builder.display_dependency()
            except ValueError as exc: check('ordinary display' in str(exc),'namespace rejection'); negatives.append({'case':'display-export-namespace','reason':str(exc)})
            else: raise ValueError('unimported export namespace admitted')
        finally: builder.module_exports=original_exports
        original_out=builder.OUT
        cp_fake=root/'cp-source-receipt'; cp_fake.mkdir()
        cp_source=cp_fake/'mp-source.c'; cp_source.write_bytes(b'one')
        changed_cp=dict(receipt); changed_cp['sources']={str(cp_source.relative_to(ROOT)):sha(cp_source)}
        (cp_fake/'build-receipt.json').write_text(json.dumps(changed_cp)); cp_source.write_bytes(b'two')
        builder.OUT=cp_fake
        try:
            try: builder.launch_content(root,ROOT/'runtime/imports/dev/vmlinux.bin',[],display_generation=23)
            except ValueError as exc:
                check('candidate source' in str(exc),'CP/MP source freeze rejection')
                negatives.append({'case':'changed-cp-mp-source','reason':str(exc)})
            else: raise ValueError('changed CP/MP source admitted')
        finally: builder.OUT=original_out
        run('positive-combined-final',enabled)
        launch=json.loads((OUT/'launch-content.json').read_text())
        check(launch['display_parameters']=={'ui_memory_only':1,'profile':builder.DISPLAY_MODEL,'generation':23,'public_owner':0},'exact display load parameters')
        check(launch['display_info_parameters']=={'info_profile':'disabled'},'exact disabled display info parameters')
        check(launch['imaging_parameters']=={'imaging_profile':'disabled'},'display without imaging keeps imaging disabled')
        check(launch['release_parameters']=={'release_profile':'disabled'} and
              launch['release_resource_completion_verified'] is False,'final launch keeps release acceptance incomplete')
        check(launch['required_load_order']==['a7m5_dmm_audio','a7m5_display_control','a7m5_cp_capid'],'static load order')
        check(len(launch['audio_content']['reservation_ranges'])==18 and
              launch['audio_content']['backing_model']=='ordinary-owned-pages' and
              not launch['audio_content']['actual_base_observed'],'original reservations with runtime buddy base')
        check(launch['audio_content']['initrd_range']==[0x208000000,0x20b000000],'actual DTB initrd consumed')
    check(receipt['imaging_401c_zero_delta_parameter_implemented'] is True and
          receipt['imaging_401c_accumulator_initial_value_verified'] is False and
          receipt['imaging_401c_post_handler_event_executed'] is False,'401c limited parameter scope')
    check(receipt['imaging_404e_bounded_work_submission_implemented'] is True and
          receipt['imaging_404e_original_CP_mode_verified'] is False and
          receipt['imaging_404e_tracking_cancel_completed'] is False,'404e queued work is not completed cancellation')
    check(receipt['imaging_4043_logical_byte_implemented'] is True and
          receipt['imaging_4043_original_prestate_verified'] is False and
          receipt['imaging_4043_downstream_APPLY_verified'] is False,'4043 is logical byte update only')
    check(receipt['imaging_409c_modulo256_counter_implemented'] is True and
          receipt['imaging_409c_original_prestate_verified'] is False and
          receipt['imaging_409c_physical_zoom_applied'] is False and
          receipt['release_on0_bounded_acceptance_implemented'] is True,'409c local counter and403d on0 limited scope')
    check(receipt['imaging_4070_bounded_callback_submission_implemented'] is True and
          receipt['imaging_4070_original_callback_executed'] is False and
          receipt['imaging_4028_local_mode_refresh_implemented'] is True and
          receipt['imaging_4028_original_state_verified'] is False and
          receipt['imaging_4028_original_ring_used'] is False,'bounded callback and local mode refresh scope')
    check(receipt['selector_profile_default']=='disabled' and receipt['selector_profile_opt_in']==builder.SELECTOR_MODEL and
          receipt['selector_4037_bounded_parameter_implemented'] is True and
          receipt['selector_original_prestate_verified'] is False and receipt['selector_tail_completed'] is False and
          receipt['selector_downstream_token_applied'] is False,'4037 local flag/token, original prestate and tails not claimed')
    result={'passed':True,'module_version':21,'compiled_two_slots_nonnull':True,'audio_bridge_abi':3,
            'mp_reply_bytes':55,'mp_native_OSAL_verified':False,'mp_original_AP_consumed':False,
            'release_profile_default':'disabled','release_profile_opt_in':builder.RELEASE_MODEL,
            'release_acceptance_only':True,'release_resource_completion_verified':False,
            'selector_profile_default':'disabled','selector_profile_opt_in':builder.SELECTOR_MODEL,
            'selector_tail_completed':False,'selector_downstream_token_applied':False,
            'imaging_4022_original_prestate_verified':False,'imaging_4022_downstream_AF_applied':False,
            'imaging_4023_original_prestate_verified':False,'imaging_4023_downstream_AF_applied':False,
            'display_commands_host':20,'imaging_commands_host':9,
            'imaging_common_apply_completed':False,'imaging_acceptance_only':True,
            'positive_profile_combinations':6,'negative_content_tests':negatives,
            'static_three_module_dependencies_checked_when_disabled':True,'originals_modified':False,
            'fixture_removed':True,'vm_started':False,'original_AP_consumed':False}
    (OUT/'build-tests.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    print('CP_CAPID_BUILD_TEST_PASS')
if __name__=='__main__': main()
