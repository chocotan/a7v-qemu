#!/usr/bin/env python3
"""One batch original-home/MENU acceptance on an independently content-gated initramfs."""
import hashlib
import base64
import json
import os
from pathlib import Path
import sys
import subprocess
import struct
import shlex
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
from a7m5_assets import ROOT, PREPARED
from a7m5_instance import KIND as INSTANCE_KIND, INSTANCE_ROOT, create_instance
from a7m5_vm import (Guest, LCD_RANGE, MP_RESOURCE_ADDR, MP_RESOURCE_BYTES, MP_RESOURCE_SHA256,
                      REMOTE_BOARD_ADDR, REMOTE_BOARD_BYTES, MPR_BACKING_RANGES, MPR_LOGICAL_WINDOW)
from a7m5_batch import PROFILE as BATCH_PROFILE, planned_dtb
from a7m5_payloads import STATIC_PAYLOADS, STATIC_PAYLOAD_ROOT, AUDIO_OUT, CP_OUT
from a7m5_accept import (VirtualKeys, capture_original_lcd, load_resource_group,
                         preserve_failure_ram, submit_original_app)

MODULES = [('/kmod/devno.ko', ''),
           ('/usr/kmod/osal_utm.ko', ''),
           ('/usr/kmod/osal_uipc.ko', 'debug=1'),
           ('/usr/kmod/utimer.ko', ''),
           ('/usr/kmod/grm_ma.ko', '')]


DISPLAY_INFO_PARAMETERS={
    'info_profile':'virtual-vdf-info-v1',
    'panel_width':640,'panel_height':480,'panel_aspect':1,
    'evf_width':0,'evf_height':0,'evf_aspect':0,
}


VIRTUAL_INITIAL_DATE = (2026, 11, 7, 12, 0, 0)


class OriginalFrameTimeout(TimeoutError):
    pass


class OriginalFrameFailure(RuntimeError):
    pass


def wait_original_frame(guest,run,stage,previous_epoch=0,timeout=90,expected_sha256=None):
    deadline=time.monotonic()+timeout
    last_count=-1
    attempt=0
    while time.monotonic()<deadline:
        console=guest.console.read_bytes()
        if guest.proc.poll() is not None or b'Entering exception monitor.' in console:
            raise RuntimeError('original guest exception/exit during '+stage)
        if any(marker in console for marker in (b'A7M5_MP_SCANOUT_STOP ',b'A7M5_UI_QUEUE_STOP ',b'A7M5_DISPLAY_REJECT ')):
            raise OriginalFrameFailure('native renderer permanently refused/stopped during '+stage)
        count=console.count(b'A7M5_DISPLAY_COMPLETED')
        if count and count!=last_count:
            last_count=count; attempt+=1
            try:
                frame=capture_original_lcd(guest,run,stage+'-%03u'%attempt)
            except ValueError as error:
                (run/(stage+'-%03u-refused.json'%attempt)).write_text(json.dumps({'error':str(error)})+'\n')
            else:
                if (frame['epoch']>previous_epoch and frame['nonzero_bytes'] and
                    (expected_sha256 is None or frame['sha256']==expected_sha256)):
                    return frame
        time.sleep(0.2)
    raise OriginalFrameTimeout('no newly completed original LCD content: '+stage)


def input_thread_readback(output):
    names=set(output.splitlines())
    required={b'I-InputMain',b'I-InputRepeat',b'I-InputRecv'}
    if not required<=names:
        raise RuntimeError('original input constructor did not establish resident Main/Repeat/Recv threads')
    return {'resident_threads_verified':True,'resident_names':sorted(name.decode() for name in required),
            'ILog_observed':b'I-InputILog' in names,
            'ILog_lifecycle':'original d6848 exits when playback flag271 is zero',
            'four_threads_observed':b'I-InputILog' in names}


def display_info_readback(output,generation):
    import struct
    p=DISPLAY_INFO_PARAMETERS
    raw=struct.pack('<4H2B',p['panel_width'],p['panel_height'],p['evf_width'],p['evf_height'],
                    p['panel_aspect'],p['evf_aspect'])
    required=[b'info_profile=virtual-vdf-info-v1 info_source_configured=1 ',
              b'panel_width=640 panel_height=480 panel_aspect=1 evf_width=0 evf_height=0 evf_aspect=0 ',
              ('source_generation='+str(generation)+' factory_values=0 ').encode(),
              b'requests=0 commits=0 replies=0 ',b'pending=0 uncertain=0 ',
              ('slot=14 known=1 revision=1 bytes=10 readback_rc=0 scalar=0x0 payload='+raw.hex()).encode()]
    if any(field not in output for field in required):
        raise RuntimeError('owned virtual VDF info geometry/aspect/source readback mismatch')
    return raw


def media_profile():
    selected=os.environ.get('A7M5_ACCEPT_MEDIA','ui-media-simulated-v1')
    if selected not in ('ui-media-simulated-v1','ui-media-empty-slots-v1'):
        raise ValueError('exact virtual media profile required')
    return selected


def original_app_command(generation):
    if type(generation) is not int or not 0<generation<1<<64:
        raise ValueError('original app generation must be a nonzero u64')
    environment={
        'A7M5_UI_SETUP_PROFILE':'ui-setup-functional-v1',
        'A7M5_UI_SETUP_CLOCK':'virtual-clock-v1',
        'A7M5_UI_SETUP_GENERATION':str(generation),
        'A7M5_UI_SETUP_LOCALE':'ui-locale-english-v1',
        'A7M5_UI_SETUP_MEDIA':media_profile(),
        'A7M5_UI_SETUP_DEFAULTS':'virtual-zero-v1',
        'A7M5_UI_TRACE_DLOPEN':'1',
        'A7M5_UI_TRACE_BACKUP':'1','A7M5_UI_TRACE_MP':'1','A7M5_UI_TRACE_VERSION':'1',
        'A7M5_UI_VIRTUAL_INPUT':'1','A7M5_UI_INPUT_CONFIG':'virtual-six-tact-resident-v1',
        'A7M5_UI_TRACE_INPUT_CONFIG':'1','A7M5_UI_TRACE_DMM':'1','A7M5_UI_INSTANCE_IDENTITY':'1',
        'A7M5_UI_TRACE_MEDIA':'1','A7M5_UI_MPR_RAM':'1','A7M5_UI_TRACE_BOOT_MODEL':'1',
        'A7M5_UI_TRACE_BOOT':'1','A7M5_UI_MONITOR_RAM':'1','A7M5_UI_TRACE_LOADER':'1',
        'A7M5_UI_BOARD_RAM':'1','A7M5_UI_CACHE_RAM':'virtual-ui-cache16-v1',
        'A7M5_UI_BT_LOG_GUARD':'1','A7M5_UI_MP_RESOURCES':'1',
        'A7M5_UI_DISPLAY':'1','A7M5_UI_INSTALL':'1','A7M5_UI_TRACE_ABORT':'1','A7M5_UI_NEW_SHIM':'1',
        'WBSHD':'/tmp_wbshd/shared.XXXXXX','TOPRC':'/etc/toprc',
        'MALLOC_OPTIONS':'gfffffffff','MALLOC_MMAP_THRESHOLD_':'131072',
        'MALLOC_CHECK_':'3','LT_ABORTREASON':'0',
    }
    software_queue=os.environ.get('A7M5_ACCEPT_SOFTWARE_GPE')
    if software_queue is not None:
        if software_queue not in ('software-owned-queue-v1','software-owned-queue-panel640-v2','software-dual-gpe-panel640-v3'):
            raise ValueError('exact software-owned GPE queue profile required')
        if software_queue in ('software-owned-queue-panel640-v2','software-dual-gpe-panel640-v3') and DISPLAY_INFO_PARAMETERS!={
            'info_profile':'virtual-vdf-info-v1','panel_width':640,'panel_height':480,'panel_aspect':1,
            'evf_width':0,'evf_height':0,'evf_aspect':0}:
            raise ValueError('virtual panel640 output and owned VDF source differ')
        environment['A7M5_UI_SOFTWARE_GPE']=software_queue
    mp_scanout=os.environ.get('A7M5_ACCEPT_MP_SCANOUT')
    if mp_scanout is not None:
        if mp_scanout!='software-mp-scanout640-v1' or software_queue!='software-dual-gpe-panel640-v3':
            raise ValueError('exact MP scanout profile and dual GPE panel640 required')
        environment['A7M5_UI_MP_SCANOUT']=mp_scanout
    preload = ('/tmp/a7m5-ui/libmonitor.so /tmp/a7m5-ui/libm5-key-observe.so '
               '/tmp/a7m5-ui/libm5-bt-log-guard.so /tmp/a7m5-ui/libm5-boot-observe.so '
               '/tmp/a7m5-ui/libm5-abort-trace.so /tmp/a7m5-ui/libm5-new-shim.so '
               '/tmp/a7m5-ui/libm5-dlopen-trace.so')
    if os.environ.get('A7M5_SD_IMAGE'):
        preload += ' /tmp/a7m5-ui/sd-ap-observe.so'
    # Diagnostic probe only: keeps the AP alive past a model system error so one run
    # enumerates every remaining refusal. Never set for an acceptance run.
    if os.environ.get('A7M5_ACCEPT_CONTINUE')=='1': environment['A7M5_UI_ABORT_CONTINUE']='1'
    if os.environ.get('A7M5_ACCEPT_TRACE_PINS')=='1': environment['A7M5_UI_TRACE_PINS']='1'
    return '\n'.join(['cd /tmp/a7m5-ui || exit 1',
        *('export '+key+'='+value for key,value in environment.items()),
        'echo ' + preload + ' > /etc/ld.so.preload',
        "/bin/busybox taskset 1 /usr/bin/bootin.elf 'target=qemu ' dmode=3 > /dev/console 2>&1 &"])


def main():
    # Visual capture uses the frozen launch assets from the current prepared root, but the
    # stored batch receipts no longer match this host; it must not be reported as acceptance.
    visual_only = os.environ.get('A7M5_ACCEPT_VISUAL_ONLY') == '1'
    selected_media=media_profile()
    host_tmp = ROOT/'runtime/tmp'
    host_tmp.mkdir(parents=True,exist_ok=True)
    os.environ['TMPDIR'] = str(host_tmp)
    run = ROOT / 'runtime/runs' / (time.strftime('ap-batch-v79-%Y%m%d-%H%M%S'))
    batch_build = json.loads((ROOT / 'validation/ui-batch-build.json').read_text())
    generation = batch_build['generation']
    if batch_build.get('status') != 'passed' or batch_build.get('vm_started') is not False:
        raise RuntimeError('full batch build/regression has not passed')
    if not visual_only:
        for relative, expected in batch_build['receipts'].items():
            if hashlib.sha256((ROOT/relative).read_bytes()).hexdigest()!=expected:
                raise RuntimeError('batch receipt changed after combined regression: '+relative)
    launch_root = ROOT/os.environ.get('A7M5_ACCEPT_LAUNCH_ROOT', batch_build['launch_root'])
    initrd = ROOT/os.environ.get('A7M5_ACCEPT_INITRD', batch_build['initrd'])
    if not visual_only and hashlib.sha256(initrd.read_bytes()).hexdigest()!=batch_build['initrd_sha256']:
        raise RuntimeError('batch initramfs changed after module/newc readback')
    dtb = planned_dtb(initrd)
    if not visual_only and hashlib.sha256(dtb.read_bytes()).hexdigest() != batch_build['dtb_sha256']:
        raise RuntimeError('batch-gated and planned DTB differ')
    keys = None
    profile_file = ROOT / 'source/bootstrap/cold-ui-boot.json'
    profile = json.loads(profile_file.read_text())
    assert profile['service_tag'] == 'boot-factor-ui-memory-v1' and profile['physical_record_verified'] is False
    assert [f['body_offset'] for f in profile['fields']] == list(range(4, 40, 4))
    words = [f['raw'] for f in profile['fields']]
    assert all(type(w) is int and 0 <= w <= 0xffffffff for w in words)
    boot_parameters = ('ui_memory_only=1 model_tag=boot-factor-ui-memory-v1 record_words=' +
                       ','.join(hex(w) for w in words))
    INSTANCE_ROOT.mkdir(mode=0o700, parents=True, exist_ok=True)
    identity_file = INSTANCE_ROOT / 'menu-ui-v1.json'
    instance_mac = create_instance(identity_file)
    print('EVIDENCE=' + str(run), flush=True)
    if not visual_only:
        subprocess.run([sys.executable, str(ROOT / 'source/services/cp-capid/build.py'),
                    '--verify-launch-root', str(launch_root), '--kernel',
                    str(PREPARED / 'imports/dev/vmlinux.bin'), '--dtb', str(dtb),
                        '--dmm-audio-profile', 'functional-audio-unit063a-v1',
                        '--display-profile', 'display-control-ui-v1', '--display-generation', str(generation),
                        '--display-info-profile',DISPLAY_INFO_PARAMETERS['info_profile'],
                        '--imaging-profile','virtual-ui-imaging-config-v1',
                        '--cec-profile','virtual-ui-cec-power-v1','--cec-initial-power','0',
                        '--release-profile','virtual-ui-release-lock-accept-v1',
                        '--selector-profile','virtual-ui-selector4037-v1',
                        '--cold-profile','virtual-cold-stage0-normal-v1','--cold-boot-words',','.join(map(str,words)),
                        '--mp-profile','virtual-ui-sparse-models-v1','--mp-boot-byte','0'], check=True)
    content_gate = json.loads((ROOT / CP_OUT / 'launch-content.json').read_text())
    if content_gate.get('status') != 'content_preflight_passed':
        raise RuntimeError('CP launch content gate did not pass')
    if content_gate.get('display_info_parameters')!=DISPLAY_INFO_PARAMETERS:
        raise RuntimeError('combined virtual display source parameters mismatch')
    if content_gate.get('imaging_parameters')!={'imaging_profile':'virtual-ui-imaging-config-v1'}:
        raise RuntimeError('combined virtual imaging handoff parameters mismatch')
    if content_gate.get('cec_parameters')!={'cec_profile':'virtual-ui-cec-power-v1','cec_initial_power':0}:
        raise RuntimeError('combined virtual CEC controller initialization parameters mismatch')
    if (content_gate.get('release_parameters')!={'release_profile':'virtual-ui-release-lock-accept-v1'} or
        content_gate.get('release_acceptance_only') is not True or
        content_gate.get('release_resource_completion_verified') is not False):
        raise RuntimeError('guarded release-lock request-only parameters mismatch')
    if (content_gate.get('selector_parameters')!={'selector_profile':'virtual-ui-selector4037-v1'} or
        content_gate.get('selector_4037_parameter_only') is not True or
        content_gate.get('selector_original_prestate_verified') is not False or
        content_gate.get('selector_tail_completed') is not False or
        content_gate.get('selector_downstream_token_applied') is not False):
        raise RuntimeError('finite selector4037 local parameters mismatch')
    if (content_gate.get('cold_parameters')!={'cold_profile':'virtual-cold-stage0-normal-v1','cold_boot_words':words} or
        content_gate.get('cold_reset_completed') is not False or
        content_gate.get('cold_physical_stage_timing_verified') is not False):
        raise RuntimeError('cold-normal shared boot record or completion boundary mismatch')
    guest = Guest(run, **BATCH_PROFILE, expected_dtb=dtb, initrd_image=initrd)
    result = {'modules': [], 'functional_lcd_enabled': True, 'app_command_attempted': False,
              'app_command_submitted': False, 'backup_driver_ready': False,
              'original_ap_verified': False, 'original_lcd_verified': False,
              'capture_verified': False, 'native_stream2_verified': False,
              'native_cp_capid_verified': False, 'physical_cp_verified': False,
              'sidb_instance_identity_consumed': False, 'media_query_verified': False}
    import struct
    words_sha256 = hashlib.sha256(struct.pack('<9I', *words)).hexdigest()
    result['cold_boot_profile'] = {'profile': profile['profile'], 'run_generation': run.name,
                                   'profile_sha256': hashlib.sha256(profile_file.read_bytes()).hexdigest(),
                                   'record_words': words, 'record_words_sha256': words_sha256,
                                   'physical_record_verified': False, 'original_model_commit_verified': False}
    result['instance_identity'] = {'kind': INSTANCE_KIND, 'host_record': str(identity_file),
                                   'bytes': 6, 'sha256': hashlib.sha256(instance_mac).hexdigest(),
                                   'nic': 'none', 'factory_identity': False}
    try:
        (run / 'instance.mac').write_bytes(instance_mac)
        if (run / 'instance.mac').read_bytes() != instance_mac:
            raise RuntimeError('virtual instance identity host readback failed')
        (run / 'instance-identity.json').write_bytes(identity_file.read_bytes())
        if guest.launch['kernel_sha256'] != content_gate['kernel_sha256']:
            raise RuntimeError('actual QEMU kernel differs from consumed content gate')
        (run / 'launch-content-consumed.json').write_text(json.dumps({
            'gate': content_gate, 'consumed_before_guest_creation': True,
            'actual_launch_kernel_sha256': guest.launch['kernel_sha256']}, indent=2) + '\n')
        (run / 'cold-boot-profile.json').write_text(json.dumps({'run_generation': run.name, **profile}, indent=2) + '\n')
        guest.wait_ready(40)
        output, rc = guest.run('cat /sys/devices/system/cpu/online; cat /proc/meminfo; echo 2 > /proc/irq/33/smp_affinity; /bin/busybox taskset -p 2 1', 10)
        (run / 'cpu-and-memory.txt').write_bytes(output)
        print(output.decode('utf-8', 'replace'), flush=True)
        if rc:
            raise RuntimeError('original AP CPU/serial separation failed')
        for path, params in MODULES:
            command = 'insmod ' + path + ' ' + params
            output, rc = guest.run(command, 12)
            print(output.decode('utf-8', 'replace'), flush=True)
            result['modules'].append({'path': path, 'returncode': rc})
            if rc:
                raise RuntimeError('required original module failed: ' + path)
        output, rc = guest.run('cat /proc/modules; cat /proc/udm/drivers; cat /proc/udm/ma_memspace_info; ls -l /dev/uipc /dev/backup /dev/utm 2>&1', 10)
        (run / 'modules-and-nodes.txt').write_bytes(output)
        print(output.decode('utf-8', 'replace'), flush=True)
        # The uipc driver exposes its own queue/handle table; read it once the modules are up so an
        # unserved qid can be named from the driver's data instead of guessed from disassembly.
        output, rc = guest.run('cat /proc/osal/uipc 2>&1', 10)
        (run / 'uipc-stat.txt').write_bytes(output)
        print(output.decode('utf-8', 'replace'), flush=True)
        output,rc=guest.run('mkdir -p /tmp/a7m5-ui && cp /'+STATIC_PAYLOAD_ROOT+'/* /tmp/a7m5-ui/',15)
        (run/'payload-guest-copy.txt').write_bytes(output)
        if rc:
            raise RuntimeError('guest copy from persistent initramfs payload directory failed')
        files={name:ROOT/relative for name,relative in STATIC_PAYLOADS.items()}
        files['instance.mac']=run/'instance.mac'
        if os.environ.get('A7M5_SD_IMAGE'):
            files['sd-fsys-probe'] = ROOT/'runtime/research/sd-sidb-validation/sd-fsys-probe'
            files['sd-ap-observe.so'] = ROOT/'runtime/research/sd-sidb-validation/sd-ap-observe.so'
        for name, expected in [('stream2-memory.ko', '81248dd036673bee86dfc1db9cc9f9f2ff7437da059c70832f895c3cc52da91a'),
                               ('a7m5-stream2-selfcheck', '65c2fd734d6a7cec486b7bbbfaf662d8ffc211f469d3a482384de6f88e90ae57')]:
            if hashlib.sha256(files[name].read_bytes()).hexdigest() != expected:
                raise RuntimeError('reviewed native candidate identity mismatch: ' + name)
        for name, receipt_dir in [('tee-transport.ko','runtime/research/tee-transport-impl'),
                                  ('cp-capid.ko',CP_OUT), ('dmm-audio.ko',AUDIO_OUT),
                                  ('display-control.ko','runtime/research/display-control-impl'),
                                  ('virtual-input.ko','runtime/research/input-batch-impl')]:
            if visual_only and name == 'display-control.ko':
                continue  # its host receipt was rebuilt after the stored gate; the gate pin still covers the module
            module_receipt=json.loads((ROOT/receipt_dir/'build-receipt.json').read_text())
            if hashlib.sha256(files[name].read_bytes()).hexdigest()!=module_receipt['artifact']['sha256']:
                raise RuntimeError('combined module receipt mismatch: '+name)
        backup_receipt=json.loads((ROOT/'runtime/research/backup-memory-impl/build-receipt.json').read_text())
        for name in ['a7m5_backup_memory.ko','a7m5_indctr_memory.ko']:
            relative=str(files[name].relative_to(ROOT))
            if backup_receipt.get('status')!='passed' or hashlib.sha256(files[name].read_bytes()).hexdigest()!=backup_receipt['artifacts'].get(relative):
                raise RuntimeError('combined Backup module receipt mismatch: '+name)
        if hashlib.sha256(files['boot-factor.ko'].read_bytes()).hexdigest() != '7388a89e65ec4e6bd8991f393edfa0c303bae1a8eb10240ba3ce7f11d2238af9':
            raise RuntimeError('reviewed boot-factor data service identity mismatch')
        if hashlib.sha256(files['upm-memory.ko'].read_bytes()).hexdigest() != '4e647b557e3da129879b0d42d0c456035a557b90b994448adc0c350de624ea77':
            raise RuntimeError('reviewed UPM memory slice identity mismatch')
        if hashlib.sha256(files['kikilog-memory.ko'].read_bytes()).hexdigest() != '250e85012d90cd4df248eb70691fc3ac5d73d0b4a8b28cf3ee132961f269de7d':
            raise RuntimeError('reviewed Kikilog memory slice identity mismatch')
        if hashlib.sha256(files['DmmConfig.bin'].read_bytes()).hexdigest() != '2a3159623ea246ec62caeb10f1b0786f3a7b40ee5291390e81bc7876bf6dc798':
            raise RuntimeError('original M5 P1 configuration identity mismatch')
        if hashlib.sha256(files['ulogio.bin'].read_bytes()).hexdigest() != 'fab14ecf349c4a6489ca0d79fec592027454f0061f279046442bfc8308e348b5':
            raise RuntimeError('original M5 P1 ulogio identity mismatch')
        receipt = json.loads((ROOT / 'runtime/research/bootstrap-kmod/ui-mode-resource/build-receipt.json').read_text())
        if receipt.get('status') != 'verified' or receipt.get('version') != 2 or receipt['artifact']['sha256'] != hashlib.sha256(files['ui-resources.ko'].read_bytes()).hexdigest():
            raise RuntimeError('UI mode module not ABI verified')
        if hashlib.sha256((ROOT / 'runtime/prepared/root/usr/lib/libMWF.so').read_bytes()).hexdigest() != 'c35ce582483bb832932225ce8b69d4adbab3b8c3dc32a30667a5df849de4cd27':
            raise RuntimeError('libMWF identity differs from monitor ABI evidence')
        result['payload_sha256'] = {}
        result['payload_delivery']='independent-initramfs-static; serial-instance-identity-only'
        for name, library in files.items():
            target = '/tmp/a7m5-ui/' + name
            expected = hashlib.sha256(library.read_bytes()).hexdigest()
            if name in ('instance.mac', 'sd-fsys-probe', 'sd-ap-observe.so'):
                payload=base64.encodebytes(library.read_bytes()).decode('ascii')
                command='mkdir -p /tmp/a7m5-ui\n/usr/bin/openssl base64 -d -out '+target+" <<'PAYLOAD_M5_UI'\n"+payload+'PAYLOAD_M5_UI\n/usr/bin/openssl dgst -sha256 '+target
            else:
                record=batch_build['module_copies'][STATIC_PAYLOAD_ROOT+'/'+name]
                if record['sha256']!=expected:
                    raise RuntimeError('embedded payload no longer matches batch: '+name)
                command='test -f '+target+' && /usr/bin/openssl dgst -sha256 '+target
            output, rc = guest.run(command, 120 if name in ('sd-fsys-probe', 'sd-ap-observe.so') else 10)
            (run / (name + '-readback.txt')).write_bytes(output)
            if rc or expected.encode() not in output:
                raise RuntimeError('payload readback failed: ' + name)
            result['payload_sha256'][name] = expected
        version_record=json.loads(files['virtual-version.json'].read_text())
        if (version_record['kind']!='virtual-current-firmware-version-v1' or
            version_record['original_installed_product_version_verified'] is not False or
            version_record['sha256']!=result['payload_sha256']['virtual-version.dat4']):
            raise RuntimeError('virtual version resource origin/content mismatch')
        command=('mkdir -p /setting/updater && '
                 'if test -e /setting/updater/dat4; then /usr/bin/openssl dgst -sha256 /setting/updater/dat4; '
                 'else cp /tmp/a7m5-ui/virtual-version.dat4 /setting/updater/dat4 && '
                 '/usr/bin/openssl dgst -sha256 /setting/updater/dat4; fi')
        output,rc=guest.run(command,10)
        (run/'virtual-version-file-readback.txt').write_bytes(output)
        if rc or version_record['sha256'].encode() not in output:
            raise RuntimeError('virtual version file conflicts or failed readback')
        result['virtual_version_resource']=version_record
        (run/'virtual-version-resource.json').write_text(json.dumps(version_record,indent=2)+'\n')
        output, rc = guest.run('dd if=/dev/mem bs=256 skip=%d count=%d | /usr/bin/openssl dgst -sha256' %
                               (MP_RESOURCE_ADDR // 256, MP_RESOURCE_BYTES // 256), 30)
        (run / 'mp-resource-readback.txt').write_bytes(output)
        if rc or MP_RESOURCE_SHA256.encode() not in output:
            raise RuntimeError('original full CPIR RAM readback mismatch')
        result['mp_resource_ram_sha256'] = MP_RESOURCE_SHA256
        output, rc = guest.run('dd if=/dev/mem bs=4096 skip=%d count=%d | /usr/bin/openssl dgst -sha256' %
                               (REMOTE_BOARD_ADDR // 4096, REMOTE_BOARD_BYTES // 4096), 20)
        (run / 'remote-board-initial-readback.txt').write_bytes(output)
        zero_hash = hashlib.sha256(bytes(REMOTE_BOARD_BYTES)).hexdigest()
        if rc or zero_hash.encode() not in output:
            raise RuntimeError('exclusive remote-board RAM initial state mismatch')
        result['remote_board_initial_ram_sha256'] = zero_hash
        output, rc = guest.run('chmod 755 /tmp/a7m5-ui/a7m5-key /tmp/a7m5-ui/a7m5-virtual-key /tmp/a7m5-ui/a7m5-stream2-selfcheck && chmod 400 /tmp/a7m5-ui/instance.mac', 10)
        if rc:
            raise RuntimeError('native key helper mode failed')
        bootstrap = json.loads((ROOT / 'runtime/research/bootstrap/build.json').read_text())
        patched_hash = bootstrap['imdb_ui_profile']['sha256']
        if result['payload_sha256']['libIMDB-ui.so'] != patched_hash:
            raise RuntimeError('UI IMDB build receipt mismatch')
        output, rc = guest.run('cp /usr/lib/libIMDB.so /tmp/a7m5-ui/libIMDB-original.so; /usr/bin/openssl dgst -sha256 /tmp/a7m5-ui/libIMDB-original.so', 10)
        (run / 'imdb-original-copy.txt').write_bytes(output)
        if rc or b'ac6e3883166425a85e27e19d2b8675f2f298c713b785d98fb524588985449aeb' not in output:
            raise RuntimeError('original IMDB recovery copy mismatch')
        output, rc = guest.run('cp /tmp/a7m5-ui/libIMDB-ui.so /usr/lib/libIMDB.so; /usr/bin/openssl dgst -sha256 /usr/lib/libIMDB.so', 10)
        (run / 'imdb-ui-readback.txt').write_bytes(output)
        if rc or patched_hash.encode() not in output:
            raise RuntimeError('UI IMDB guest readback mismatch')
        result['imdb_ui_profile'] = bootstrap['imdb_ui_profile']
        isolate = ('mkdir -p /tmp/a7m5-ui/modules-off/usr/kmod /tmp/a7m5-ui/modules-off/kmod; '
                   'for path in /usr/kmod/*.ko /kmod/*.ko; do '
                   'case "$path" in /kmod/devno.ko|/usr/kmod/osal_utm.ko|/usr/kmod/osal_uipc.ko|'
                   '/usr/kmod/utimer.ko|/usr/kmod/grm_ma.ko|/usr/kmod/dmm.ko|/usr/kmod/osal_ulogio.ko|'
                   '/usr/kmod/a7m5_dmm_audio.ko|/usr/kmod/a7m5_display_control.ko|/usr/kmod/a7m5_cp_capid.ko|'
                   '/usr/kmod/a7m5_virtual_input.ko|/usr/kmod/a7m5_ui_setup.ko|/usr/kmod/a7m5_tee_transport.ko) continue;; esac; '
                   'if test -f "$path"; then mv "$path" "/tmp/a7m5-ui/modules-off$path" || exit $?; fi; done; '
                   'mv /usr/lib/libUsbBusPower.so /tmp/a7m5-ui/modules-off/; '
                   'ls -l /usr/kmod')
        stream_parameters = ('ui_memory_only=1 backing_base=' + ','.join(hex(a) for a, b in MPR_BACKING_RANGES) +
                             ' backing_length=' + ','.join(hex(b-a) for a, b in MPR_BACKING_RANGES) +
                             ' logical_alias=%#x logical_size=%#x' %
                             (MPR_LOGICAL_WINDOW[0], MPR_LOGICAL_WINDOW[1]-MPR_LOGICAL_WINDOW[0]))
        resource_modules = ['/tmp/a7m5-ui/a7m5_backup_memory.ko seed_indctr=1 seed_setup=1 serve_sync=1',
                       '/tmp/a7m5-ui/a7m5_indctr_memory.ko',
                       '/tmp/a7m5-ui/ui-resources.ko ui_only_no_ssbi=1',
                       '/usr/kmod/osal_ulogio.ko ulogio_initfile=/tmp/a7m5-ui/ulogio.bin',
                       '/usr/kmod/dmm.ko DmmConfig=/tmp/a7m5-ui/DmmConfig.bin',
                       '/tmp/a7m5-ui/kikilog-memory.ko ui_memory_only=1',
                       '/tmp/a7m5-ui/upm-memory.ko ui_memory_only=1 level=100 lower=20 upper=30',
                       '/tmp/a7m5-ui/boot-factor.ko ' + boot_parameters,
                       '/tmp/a7m5-ui/stream2-memory.ko ' + stream_parameters,
                       '/usr/kmod/a7m5_dmm_audio.ko isolated_only=1 model_tag=functional-audio-unit063a-v1',
                       '/usr/kmod/a7m5_display_control.ko ui_memory_only=1 profile=display-control-ui-v1 public_owner=0 generation='+str(generation)+
                       ' '+ ' '.join(key+'='+str(value) for key,value in DISPLAY_INFO_PARAMETERS.items()),
                       '/usr/kmod/a7m5_virtual_input.ko ui_memory_only=1 profile=virtual-six-tact-resident-v1 status_qid=0x807a0060',
                       '/usr/kmod/a7m5_ui_setup.ko ui_memory_only=1 profile=ui-setup-functional-v1 clock_model=virtual-clock-v1 generation='+str(generation)+
                       ' initial_fields=0,0,1 initial_date='+','.join(map(str,struct.pack('<H6BHHB3x',*VIRTUAL_INITIAL_DATE,0,0,0,1)))+
                       ' initial_zone=0,0,0,0,0,0,0,0 locale_profile=ui-locale-english-v1 locale_summer_name=1 media_profile='+selected_media]
        resource_results=load_resource_group(guest,run,resource_modules)
        result['modules'].extend(resource_results)
        module_failures=[item for item in resource_results if item['returncode']]
        output,metadata_rc=guest.run('cat /proc/iomem; cat /proc/modules; cat /proc/cmdline',15)
        (run/'resource-admission-state.txt').write_bytes(output)
        result['resource_admission_metadata_rc']=metadata_rc
        if module_failures:
            result['resource_module_failures']=module_failures
            raise RuntimeError('resource module group failed: '+json.dumps(module_failures))
        output,rc=guest.run('cat /dev/a7m5-dmm-audio && cat /dev/a7m5-display-control-state && '
                            'ls -l /dev/a7m5-virtual-input /dev/a7m5-ui-setup',15)
        (run/'new-services-initial-state.txt').write_bytes(output)
        result['new_services_initial_state_rc']=rc
        if rc:
            raise RuntimeError('new service initial-state readback failed')
        output,rc=guest.run('cat /dev/a7m5-display-control-state',15)
        (run/'display-info-source-initial-state.txt').write_bytes(output)
        if rc:
            raise RuntimeError('owned virtual VDF info source diagnostic command failed')
        info_raw=display_info_readback(output,generation)
        result['display_device_info_profile']={'parameters':DISPLAY_INFO_PARAMETERS,'initial_raw10':info_raw.hex(),
            'initial_source_readback_verified':True,'original_query_consumed':False,
            'original_frame_geometry_verified':False,'physical_or_factory_values_verified':False,'ready_claim':False}
        output,rc=guest.run('cat /dev/a7m5-ui-setup',15)
        (run/'ui-locale-initial-state.txt').write_bytes(output)
        locale_raw=(bytes([1])+bytes([2])*35+bytes([0,1])).hex()
        required_locale=[b'locale_profile=ui-locale-english-v1 locale_enabled=1 locale_count=38 ',
                         b'locale_current=0 locale_english=1 locale_summer_name=1 ',
                         ('locale_raw_hex='+locale_raw).encode(),
                         b'locale_asset_guard_expected=11 locale_asset_guard_passed=11 ',
                         b'locale_reads=0 locale_writes=0 ']
        if rc or any(field not in output for field in required_locale):
            raise RuntimeError('M5 UI locale data/asset/initial-count readback mismatch')
        result['ui_locale_profile']={'profile':'ui-locale-english-v1','destination_fields':36,
            'field_count':38,'initial_data_hex':locale_raw,'original_asset_guards':11,
            'current_language':'English','current_raw':0,'summer_name_raw':1,
            'summer_name_choice':'explicit virtual logical0','factory_saved_values_verified':False,
            'full_Backup_bank_implemented':False,'original_AP_consumed':False}
        media_config=bytearray(128)
        for slot in range(2):
            start=slot*64
            media_config[start:start+4]=(0x7f4d0001+slot).to_bytes(4,'little')
            media_config[start+4:start+6]=((0xdf00+slot*16) if selected_media=='ui-media-empty-slots-v1' else 0xe100).to_bytes(2,'little')
            media_config[start+12]=1<<slot
            media_config[start+15]=0x80
            if selected_media=='ui-media-empty-slots-v1':media_config[start+19]=4<<slot
        required_media=[(f'media_profile={selected_media} media_enabled=1 media_cfg_slots=2 ').encode(),
                        ('media_config_raw_hex='+media_config.hex()).encode(),
                        b'media_asset_guard_expected=3 media_asset_guard_passed=3 ',
                        b'media_reads=0 media_bytes=0 ']
        if selected_media=='ui-media-empty-slots-v1':
            required_media.append(b'rm_empty_registered=1 rm_notify=0x0 rm_requests=0 rm_configs=0 rm_notifications=0 rm_request_frees=0 rm_replies=0 rm_rejected=0 ')
        if any(field not in output for field in required_media):
            raise RuntimeError('M5 UI media full128B config/asset/initial-count readback mismatch')
        result['ui_media_profile']={'profile':selected_media,'logical_id':'7f4d0001',
            'logical_id_origin':'explicit virtual owner token, not Sony factory data',
            'descriptor_device_id':'df00/df10' if selected_media=='ui-media-empty-slots-v1' else 'e100',
            'descriptor_path':'/nondev/rm1,/nondev/rm2' if selected_media=='ui-media-empty-slots-v1' else '/nondev/simulate',
            'logical_ids':['7f4d0001','7f4d0002'],'configured_slots':2,
            'attribute_indices_by_slot':[[8,39,66],[9,39,67]] if selected_media=='ui-media-empty-slots-v1' else [[8,39],[9,39]],'source_revision':2,
            'role':'explicit independent virtual software Slot0/Slot1, not physical cards','config_raw_hex':media_config.hex(),
            'config_sha256':hashlib.sha256(media_config).hexdigest(),'original_asset_guards':3,
            'original_config_consumed':False,'original_inout_notification_consumed':False,
            'NoCard_verified':False,'filesystem_or_physical_ready_verified':False}
        output, rc = guest.run('ls -l /dev/stream2; cat /sys/class/misc/stream2/dev; /tmp/a7m5-ui/a7m5-stream2-selfcheck', 60)
        (run / 'stream2-native-selfcheck.txt').write_bytes(output)
        result['stream2_selfcheck_rc'] = rc
        if rc or b'M5_STREAM2_NATIVE_DONE domains=3 produced_bytes=192 cross_channel=1 restored=1 fork_fd_rejected=1 vma_dontcopy=1' not in output:
            raise RuntimeError('actual stream2 mapping/DDR/restore selfcheck failed')
        result['native_stream2_verified'] = True
        cp_module = '/usr/kmod/a7m5_cp_capid.ko ui_memory_only=1 model_tag=cp-capid-native-empty-ring-v1 table_offset=0x0 hdmi_profile=disconnected-control-v1 dmm_audio_profile=functional-audio-unit063a-v1 display_profile=display-control-ui-v1 mp_profile=virtual-ui-sparse-models-v1 mp_boot_byte=0 imaging_profile=virtual-ui-imaging-config-v1 cec_profile=virtual-ui-cec-power-v1 cec_initial_power=0 release_profile=virtual-ui-release-lock-accept-v1 selector_profile=virtual-ui-selector4037-v1 cold_profile=virtual-cold-stage0-normal-v1 cold_boot_words=' + ','.join(map(str,words))
        output, rc = guest.run('insmod ' + cp_module, 90)
        (run / 'cp-capid-load.txt').write_bytes(output)
        result['modules'].append({'path': cp_module, 'returncode': rc})
        if rc:
            raise RuntimeError('normal CP public provider failed to load')
        output, rc = guest.run('cat /dev/a7m5-cp-capid-state; cat /proc/modules', 15)
        (run / 'cp-capid-initial-state.txt').write_bytes(output)
        if rc or b'registered=1 phase=1 pending=0 quarantined=0' not in output or b'asset_files_hashed=9' not in output:
            raise RuntimeError('normal CP provider actual initial state mismatch')
        if b'hdmi_profile=disconnected-control-v1 control_generation=1 model_created=7 model_bound=4 model_readback_rc=0' not in output:
            raise RuntimeError('explicit HDMI owned objects/bindings not established')
        if b'hdmi_tc_known=0 hdmi_tc_output_u32=0x0 hdmi_tc_model_readback_rc=0 hdmi_tc_writes=0 hdmi_tc_readbacks=0 ' not in output:
            raise RuntimeError('HDMI TC scalar must start unknown with zero writes/readbacks')
        result['hdmi_tc_output_profile']={'domain':'explicit static TC parameter operation in disconnected-control-v1',
            'initial_known':False,'original_request_consumed':False,'physical_timecode_or_active_output_verified':False}
        if b'mp_profile=virtual-ui-sparse-models-v1 mp_boot_byte=0 mp_enabled=1 mp_bound=0 mp_pending=0 mp_quarantined=0' not in output:
            raise RuntimeError('explicit MP owned control/profile not established')
        required_imaging=[b'imaging_profile=virtual-ui-imaging-config-v1 imaging_enabled=1 ',
                          b'imaging_accepted=0 imaging_handler_effects=0 imaging_readbacks=0 imaging_dirty=0 ',
                          b'imaging_dirty_revision=0 functional_apply_pending=0 downstream_applied=0 imaging_replies=0 ',
                          b'imaging_40b8_known=0 ',b'imaging_402a_known=0 ',b'imaging_40af_known=0 ',
                          b'imaging_params=local imaging_params_slots=285 revision=0 writes=0 last_command=0x0 event_pending=0 original_CP_prestate=unknown downstream_applied=0']
        if any(field not in output for field in required_imaging):
            raise RuntimeError('owned imaging parameter unknown/dirty0/zero-counter initial state mismatch')
        required_401c=[b'imaging_401c_known=0 imaging_401c_revision=0 imaging_401c_raw16=00000000000000000000000000000000 ',
                       b'imaging_401c_accumulator_known=0 imaging_401c_accumulator_u32=0x0 ',
                       b'imaging_401c_accumulator_revision=0 imaging_401c_event_pending=0 original_CP_event_executed=0']
        required_401c += [('imaging_401c_field%u_known=0 imaging_401c_field%u_u32=0x0 imaging_401c_field%u_revision=0' % (i,i,i)).encode('ascii') for i in range(6)]
        if any(field not in output for field in required_401c):
            raise RuntimeError('401c parameter words and accumulator must start unknown without invented seed')
        required_tracking=[b'imaging_tracking_origin=0x55494643 imaging_tracking_mode_known=1 imaging_tracking_mode=0 ',
                           b'imaging_tracking_initial_writes=1 imaging_tracking_initial_readbacks=1 ',
                           b'imaging_tracking_queued=0 imaging_tracking_bytes=0 imaging_tracking_work12=000000000000000000000000 ',
                           b'imaging_tracking_submitted=0 imaging_tracking_dequeued=0 imaging_tracking_processed=0 ',
                           b'imaging_tracking_completed=0 imaging_tracking_event_pending=0 original_internal_OSAL_executed=0 original_CP_mode_verified=0']
        if any(field not in output for field in required_tracking):
            raise RuntimeError('explicit virtual tracking mode and empty private work slot readback mismatch')
        if b'hdmi_generic_count=0 hdmi_generic_writes=0 hdmi_generic_local_store=1 ' not in output:
            raise RuntimeError('local HDMI generic store initial state mismatch')
        required_4022=[b'imaging_4022_origin=0x55414632 fields_known=0x7fff gate_known=1 clear_state_known=1 counter_known=1 ',
                       b'initial_writes=20 initial_readbacks=20 revision=0 gate=0 clear_state=0 change_counter=0 ',
                       b'af_area=0x0 spot_x=0 spot_y=0 local=0 semiwide=0 semimulti=0 semiwide_ex=0 ',
                       b'spot_size=0x0 tracking_mode=0x0 hv_state=0x0 registered_state=0x0 custom_mr_exec=0x0 custom_mr_check=0x0 ',
                       b'state_804=0x0 value_89c=0x0 frame_width=0 frame_height=0 event_pending=0 route_record_sent=0 checker_executed=0 ',
                       b'resource_completed=0 downstream_applied=0 original_CP_prestate=unknown original_event_executed=0 physical_AF_applied=0']
        if any(field not in output for field in required_4022):
            raise RuntimeError('4022 explicit local AF resource initial readback mismatch')
        if b'imaging_4043_known=0 imaging_4043_logical_byte=0 imaging_4043_revision=0 original_CP_prestate_verified=0' not in output:
            raise RuntimeError('4043 logical byte must start unknown without invented original prestate')
        result['imaging_4043_profile']={'original_name':'SET_P_SHIFT_RESET','original_request_consumed':False,
            'logical_byte_initially_unknown':True,'original_prestate_verified':False,
            'downstream_apply_verified':False,'physical_ASIC_verified':False}
        required_zoom=[b'imaging_direct_zoom_origin=0x55445a4d imaging_direct_zoom_known=1 imaging_direct_zoom_logical_byte=0 ',
                       b'imaging_direct_zoom_revision=0 imaging_direct_zoom_initial_writes=1 imaging_direct_zoom_initial_readbacks=1 ',
                       b'original_CP_prestate_verified=0 physical_zoom_applied=0']
        if any(field not in output for field in required_zoom):
            raise RuntimeError('new local DirectZoom counter origin/initial readback mismatch')
        result['imaging_409c_profile']={'counter_origin':'new independently owned local functional byte, not Sony prestate',
            'initial_counter':0,'modulo256':True,'candidate_wire_not_yet_observed':True,
            'original_request_consumed':False,'downstream_apply_verified':False,'physical_zoom_applied':False}
        required_mode=[b'imaging_parameter_mode_origin=0x55504d4d imaging_parameter_mode_known=1 imaging_parameter_mode_logical=1 ',
                       b'imaging_parameter_mode_revision=0 imaging_parameter_mode_initial_writes=1 imaging_parameter_mode_initial_readbacks=1 ',
                       b'original_CP_state_verified=0']
        if any(field not in output for field in required_mode):
            raise RuntimeError('4028 explicit local mode resource and initial readback mismatch')
        result['imaging_4028_profile']={'source_origin':'new local functional parameter mode, not original CP state',
            'initial_mode':1,'initial_readback_verified':True,'original_state_verified':False,
            'candidate_wire_not_yet_observed':True,'ring_used':False,'physical_APPLY_verified':False}
        required_callback=[b'imaging_callback_origin=0x55434243 imaging_callback_queued=0 imaging_callback_bytes=0 ',
                           b'imaging_callback_work28=00000000000000000000000000000000000000000000000000000000 ',
                           b'imaging_callback_submitted=0 imaging_callback_dequeued=0 imaging_callback_processed=0 ',
                           b'imaging_callback_completed=0 imaging_callback_event_pending=0 ',
                           b'original_callback_executed=0 original_1010_notification_sent=0']
        if any(field not in output for field in required_callback):
            raise RuntimeError('4070 private callback slot must start empty with known origin')
        result['imaging_4070_profile']={'slot_origin':'new private descriptor job, not original CP RTOS queue',
            'descriptor_bytes':28,'slot_capacity':1,'candidate_wire_not_yet_observed':True,
            'actual_callback_executed':False,'original_1010_notification_sent':False,'tracking_or_capture_complete':False}
        result['imaging_404e_profile']={'mode_origin':'new independently owned UI resource, not Sony initial mode',
            'mode_known':True,'mode':0,'mode_initial_readback_verified':True,
            'slot_capacity':1,'original_CP_queue_capacity_inferred':False,
            'actual_work_submission_verified':False,'original_internal_OSAL_executed':False,
            'tracking_cancel_completed':False,'physical_ASIC_verified':False}
        result['imaging_401c_profile']={'subset':'actual original zero16 payload with zero signed delta',
            'initial_six_words_known':False,'accumulator_initial_value_verified':False,
            'unknown_accumulator_must_remain_unknown':True,'original_CP_event_executed':False,
            'original_request_consumed':False,'downstream_applied':False,'physical_ASIC_verified':False}
        result['imaging_config_profile']={'name':'virtual-ui-imaging-config-v1','source':'80020002',
            'destination':'90030001','commands':['40b8','402a','40af','401c','404e','4043','409c','4070','4028'],'initial_words_known':False,
            'initial_common_dirty':0,'original_handoff_consumed':False,
            'downstream_applied':False,'physical_ASIC_verified':False}
        required_cec=[b'cec_profile=virtual-ui-cec-power-v1 cec_initial_power=0 cec_enabled=1 cec_initialized=1 cec_known=1 cec_suspended=0 ',
                      b'cec_status=0 cec_logical_state=0 cec_desired_power=0 cec_applied_power=0 cec_control_power=0 ',
                      b'cec_initial_writes=1 cec_initial_readbacks=1 ',
                      b'cec_apply_count=0 cec_control_readbacks=0 cec_get_count=0 cec_commits=0 cec_rollbacks=0 ']
        if any(field not in output for field in required_cec):
            raise RuntimeError('virtual CEC controller explicit-off/init/readback initial state mismatch')
        result['cec_power_profile']={'name':'virtual-ui-cec-power-v1','initial_power':0,
            'initial_source':'new explicit virtual controller, not Sony factory state',
            'controller_and_state_initial_readback_verified':True,'original_request_consumed':False,
            'physical_CEC_communication_verified':False,'external_HDMI_connected':False}
        required_release=[b'release_profile=virtual-ui-release-lock-accept-v1 release_enabled=1 release_initialized=1 ',
                          b'release_requested_known=1 release_suppressed_known=1 release_deferred_known=1 ',
                          b'release_requested=0x0 release_suppressed=0x0 release_effective=0x0 release_outstanding=0 ',
                          b'release_cookie_known=1 release_cookie=0xffffffff release_hold_known=0 release_other_known=0 ',
                          b'release_initial_writes=1 release_initial_readbacks=1 ',
                          b'release_accepted=0 release_enqueued=0 release_retired=0 release_inventories=0 release_unbound_inventories=0 ',
                          b'release_no_frame_reads=0 release_table_bytes=0 release_arbiter_pending=0 ',
                          b'release_maintenance_pending=0 release_resource_completed=0 physical_CP_verified=0']
        if any(field not in output for field in required_release):
            raise RuntimeError('new virtual request manager creation/readback mismatch')
        result['release_lock_profile']={'name':'virtual-ui-release-lock-accept-v1',
            'new_owned_request_manager_initial_readback_verified':True,'original_request_consumed':False,
            'guard_scope':'whole cap records empty plus live no-frame source and owner/generation, not all Sony slots idle',
            'arbitration_executed':False,'resource_completion_verified':False,'physical_CP_verified':False}
        required_selector=[b'selector_profile=virtual-ui-selector4037-v1 selector_enabled=1 selector_initialized=1 ',
                           b'selector_origin=0x55535337 slots=26 last_index=0 selector_flag_known=1 selector_flag=0 ',
                           b'selector_token_known=0 selector_token=0x0 selector_revision=0 selector_readbacks=0 ',
                           b'selector_accepted=0 selector_tail_pending=0 selector_event_sent=0 selector_resource_completed=0 ',
                           b'original_prestate=unknown downstream_token_applied=0']
        if any(field not in output for field in required_selector):
            raise RuntimeError('new local selector4037 flag/token initial readback mismatch')
        if b'cold_profile=virtual-cold-stage0-normal-v1 cold_enabled=1 cold_stage=0 cold_eligible=1 cold_attempted=0' not in output:
            raise RuntimeError('cold-normal initialized phase readback mismatch')
        result['cp_cold_normal_profile']={'name':'virtual-cold-stage0-normal-v1',
            'boot_words':words,'trigger':'first successful CAP1002 by same im owner',
            'initial_phase_readback_verified':True,'reset_completed':False,
            'physical_stage_timing_verified':False,'original_AP_consumed':False}
        result['selector_4037_profile']={'name':'virtual-ui-selector4037-v1',
            'new_owned_selector12_initial_readback_verified':True,'original_prestate_verified':False,
            'original_request_consumed':False,'tail_completed':False,'downstream_token_applied':False,
            'conditional_event_sent':False,'resource_completion_verified':False}
        result['cp_mp_profile']={'model':'virtual-ui-sparse-models-v1','boot_byte':0,
            'snapshot_models':[7,10,11,12],'snapshot_bytes':55,'original_ap_consumed':False,
            'physical_cp_verified':False,'physical_cmos_verified':False}
        result['cp_capid_profile'] = {'model': 'cp-capid-native-empty-ring-v1', 'table_offset': 0,
                                    'hdmi_profile': 'disconnected-control-v1', 'physical_hdmi_verified': False,
                                    'logical': MPR_LOGICAL_WINDOW[0], 'physical': MPR_BACKING_RANGES[2][0],
                                    'table_bytes': 0x4014, 'valid_capture_records': 0, 'physical_cp_verified': False}
        # Hash original PUB bytes before isolating its file; never load the hardware module.
        output, rc = guest.run(isolate, 15)
        (run / 'hardware-isolation.txt').write_bytes(output)
        if rc:
            raise RuntimeError('UI-only guest module isolation failed')
        output, rc = guest.run('/usr/bin/openssl dgst -sha256 /tmp/a7m5-ui/modules-off/usr/kmod/uipcpub-if.ko', 10)
        (run / 'isolated-pub-readback.txt').write_bytes(output)
        if rc or b'684850db6e0d7845adc520d753d29d1c2749aa69dd098ae75857abeddddcd8b9' not in output:
            raise RuntimeError('isolated original PUB asset readback mismatch')
        output, rc = guest.run('cat /proc/modules; cat /proc/udm/drivers; ls -l /dev/usb/kikilog', 10)
        (run / 'dmm-live.txt').write_bytes(output)
        output, rc = guest.run('cat /dev/a7m5-upm-state', 10)
        (run / 'upm-initial-state.txt').write_bytes(output)
        if rc or (b'factor_qid=0x809243d8 factor_registered=1 ' not in output or
                  b'factor_requests=0 factor_gets=0 factor_sets=0 factor_rejected=0 factor_revision=0 ' not in output or
                  b'heat_qid=0x80924223 heat_registered=1 ' not in output or
                  b'heat_requests=0 heat_gets=0 heat_sets=0 heat_rejected=0 heat_revision=0 ' not in output or
                  b'extra_lens_qid=0x809245dc extra_lens_registered=1 extra_mss_qid=0x80924220 extra_mss_registered=1 ' not in output or
                  b'extra_requests=0 extra_rejected=0 extra_revision=0 ' not in output):
            raise RuntimeError('virtual UPM power-factor/thermal/extra sync queue initial state mismatch')
        result['upm_factor_profile']={'qid':'0x809243d8','origin':'explicit virtual store; record bytes are guest-provided or zero, not Sony factor data',
            'bytes':72,'commands':['0x92000111','0x92000112','0x92000113'],'stored_snapshot_supported':False,
            'registered_before_original_ap':True,'original_handler_contract':'upm.ko .text+0x22250 via osal_reg_sync_msg_queue_cb',
            'physical_power_factor_verified':False,
            'thermal':{'qid':'0x80924223','origin':'explicit virtual zero table; not Sony thermal values',
                'bytes':8,'commands':['0x920111','0x920112','0x920113'],
                'notifications_sent':False,'physical_thermal_verified':False},
            'extra':{'lens_qid':'0x809245dc','mss_qid':'0x80924220',
                'origin':'explicit virtual accept-without-data; original async data notifications are not sent',
                'commands':['0x920111','0x920112','0x920113','0x920202'],
                'notifications_sent':False,'physical_verified':False}}
        output, rc = guest.run('cat /dev/a7m5-boot-factor', 10)
        (run / 'boot-factor-initial-state.txt').write_bytes(output)
        if rc or words_sha256.encode() not in output:
            raise RuntimeError('boot-factor complete initial record readback mismatch')
        result['virtual_power_profile'] = {'model': 'stable-external-mains-v1', 'level': 100, 'lower': 20, 'upper': 30, 'physical_battery': False}
        fontlist_hash = hashlib.sha256((ROOT / 'runtime/prepared/root/usr/share/app/fontlist.dat').read_bytes()).hexdigest()
        output, rc = guest.run('cp /usr/share/app/fontlist.dat /tmp/a7m5-ui/TEXTRM_FONT_LIST; /usr/bin/openssl dgst -sha256 /tmp/a7m5-ui/TEXTRM_FONT_LIST', 10)
        (run / 'textrm-original-list-readback.txt').write_bytes(output)
        if rc or fontlist_hash.encode() not in output:
            raise RuntimeError('original TextRM list readback mismatch')
        result['textrm_original_list_sha256'] = fontlist_hash
        output, rc = guest.run('insmod /usr/kmod/a7m5_tee_transport.ko ui_memory_only=1 profile=virtual-tee-unavailable-v1; load_rc=$?; test "$load_rc" = 0 && test -c /dev/tee0 && cat /sys/module/a7m5_tee_transport/parameters/profile', 15)
        (run/'tee-transport-load.txt').write_bytes(output)
        if rc or b'virtual-tee-unavailable-v1' not in output:
            raise RuntimeError('virtual TEE transport registration or device readback failed')
        result['virtual_TEE']={'profile':'virtual-tee-unavailable-v1','device_registered':True,
            'shared_memory_native_consumed':False,'TA_available':False,'cipher_executed':False,
            'physical_secure_world':False,'origin':'explicit virtual transport; not Sony data'}
        if os.environ.get('A7M5_SD_IMAGE'):
            for path in ('/tmp/a7m5-ui/modules-off/usr/kmod/mcmn_drv.ko',
                         '/tmp/a7m5-ui/modules-off/usr/kmod/mmc_drv.ko'):
                output, rc = guest.run('insmod ' + path, 90)
                result['modules'].append({'path': path, 'returncode': rc})
                if rc:
                    (run / 'sd-driver-error.txt').write_bytes(output)
                    raise RuntimeError('virtual SD driver failed: ' + path)
            output, rc = guest.run('cat /proc/modules; cat /proc/udm/drivers; ls -l /dev', 15)
            (run / 'sd-driver-readback.txt').write_bytes(output)
            result['virtual_sd_driver_readback'] = rc == 0
            probe_path = os.environ.get('A7M5_SD_PROBE_PATH', 'A:/SDPROBE.TXT')
            output, rc = guest.run('chmod 755 /tmp/a7m5-ui/sd-fsys-probe && '
                                   'LD_PRELOAD=/tmp/a7m5-ui/sd-ap-observe.so '
                                   '/tmp/a7m5-ui/sd-fsys-probe ' + shlex.quote(probe_path), 180)
            (run / 'sd-fsys-probe.txt').write_bytes(output)
            result['virtual_sd_fsys_readback'] = rc == 0 and b'SD_FSYS_READBACK_PASS' in output
            if not result['virtual_sd_fsys_readback']:
                raise RuntimeError('original Fsys SD readback failed')
        command=original_app_command(generation)
        (run/'original-app-startup.sh').write_text(command+'\n',encoding='ascii')
        output, rc = submit_original_app(guest, result, command)
        print(output.decode('utf-8', 'replace'), flush=True)
        time.sleep(16)
        try:
            polled, poll_rc = guest.run('cat /dev/a7m5-display-control-state', 10)
            (run / 'display-state-at-16s.txt').write_bytes(polled)
            result['display_state_poll_rc'] = poll_rc
        except Exception as poll_error:
            result['display_state_poll_error'] = str(poll_error)
            result['serial_boundary_uncertain'] = True
        first=wait_original_frame(guest,run,'initial-ui')
        geometry_matches=(first['width']==DISPLAY_INFO_PARAMETERS['panel_width'] and
                          first['height']==DISPLAY_INFO_PARAMETERS['panel_height'])
        result['display_device_info_profile']['original_frame_geometry_verified']=geometry_matches
        result['display_device_info_profile']['actual_original_frame_geometry']=[first['width'],first['height']]
        if not geometry_matches:
            raise RuntimeError('original LCD frame differs from explicit virtual display source geometry')
        output,rc=guest.run('for entry in /proc/[0-9]*/comm; do read -r name < "$entry" || continue; '
                           'case "$name" in im.elf|im) p=${entry%/comm}; echo PROCESS "$p" "$name"; '
                           'for thread in "$p"/task/[0-9]*; do cat "$thread/comm"; done;; esac; done',15)
        (run/'original-input-threads.txt').write_bytes(output)
        if rc:raise RuntimeError('original input thread census command failed')
        result['original_input_threads']=input_thread_readback(output)
        result['original_input_four_threads_observed']=result['original_input_threads']['four_threads_observed']
        result['original_lcd_verified']=True
        keys=VirtualKeys(guest,run,generation)
        keys.start()
        # The verified first-use touch guide needs one normal ENTER before the shooting home.
        if visual_only and first['sha256']=='7c06ba3274ca2d1fee26f66ee45010aafe267259d974f730c526c9670776c45a':
            keys.command('tap ENTER')
            first=wait_original_frame(guest,run,'home',first['epoch'],timeout=180,
                                      expected_sha256='62ce1bbdd8fc9013797c0e30591a9f8875183c02027b02ffcf8fe8417b47afa3')
            result['visual_first_use_enter']=True
        stable={'menu':'c4c7d8f7f65c4f65a4e60b185bf7849d1df4ad0a68a8eea4e17c0c27ba6d2b06',
                'menu-down':'d638e813078c35b2eea3e05cf2317cede35e563bc4fc0b44f71e54a463d25397',
                'menu-up':'b6b518679a696bc1e1bbce43a890e7a2fb43ef5b042adf414a48fdedaf3c933d'} if visual_only else {}
        keys.command('tap MENU')
        menu=wait_original_frame(guest,run,'menu',first['epoch'],expected_sha256=stable.get('menu'))
        keys.command('tap DOWN')
        down=wait_original_frame(guest,run,'menu-down',menu['epoch'],expected_sha256=stable.get('menu-down'))
        keys.command('tap UP')
        up=wait_original_frame(guest,run,'menu-up',down['epoch'],expected_sha256=stable.get('menu-up'))
        keys.command('tap MENU')
        returned=wait_original_frame(guest,run,'returned-ui',up['epoch'],expected_sha256=first['sha256'])
        keys.close(); keys=None
        result['stages']={'initial':first,'menu':menu,'down':down,'up':up,'returned':returned}
        result['menu_pixels_differ']=first['sha256']!=menu['sha256']
        result['menu_focus_pixels_changed']=down['sha256']!=menu['sha256']
        result['return_pixels_identical']=first['sha256']==returned['sha256']
        result['page_content_review_required']=True
        result['physical_input_enqueue_readback_passed']=True
        # Page identity is confirmed from these original images, not inferred from dispatch alone.
        inspect = ('ps; cat /proc/modules; cat /dev/a7m5-upm-state; cat /dev/a7m5-boot-factor; cat /dev/a7m5-cp-capid-state; cat /dev/a7m5-ui-setup; '
                   'for entry in /proc/[0-9]*/comm; do read -r name < "$entry" || continue; '
                   'case "$name" in im.elf|bootin.elf) p=${entry%/comm}; '
                   'echo PROCESS "$p" "$name"; cat "$p/maps"; '
                   'for thread in "$p"/task/[0-9]*; do echo THREAD "$thread"; '
                   'cat "$thread/comm" "$thread/wchan" "$thread/syscall" "$thread/stack"; done;; esac; done; '
                   'echo APP-STDERR-BEGIN; /bin/busybox tail -n 60 /tmp/a7m5-ui/app-stderr.txt; '
                   'echo APP-STDERR-END; echo DMESG-BEGIN; /bin/busybox dmesg | /bin/busybox tail -n 80; echo DMESG-END')
        output, rc = guest.run(inspect, 25)
        (run / 'app-and-processes.txt').write_bytes(output)
        print(output.decode('utf-8', 'replace'), flush=True)
        guest.qmp('stop')
        guest.qmp('pmemsave', {'val': MPR_BACKING_RANGES[2][0], 'size': 0x5000,
                              'filename': str((run / 'capid-table.bin').resolve())})
        guest.qmp('pmemsave', {'val': LCD_RANGE[0], 'size': LCD_RANGE[1] - LCD_RANGE[0],
                              'filename': str((run / 'functional-lcd.bin').resolve())})
        guest.qmp('pmemsave', {'val': 0x201053400, 'size': 0x8000,
                              'filename': str((run / 'native-monitor-ring.bin').resolve())})
    except BaseException as error:
        result['error'] = type(error).__name__ + ': ' + str(error)
        console=guest.console.read_bytes()
        abort_lines=[line for line in console.splitlines() if b'A7M5_ABORT' in line]
        if abort_lines:
            (run/'abort-trace.txt').write_bytes(b'\n'.join(abort_lines)+b'\n')
            result['abort_trace_lines']=len(abort_lines)
        if isinstance(error,(OriginalFrameTimeout,OriginalFrameFailure)) and b'Entering exception monitor.' not in guest.console.read_bytes():
            inspect=('ps; for entry in /proc/[0-9]*/comm; do read -r name < "$entry" || continue; '
                     'case "$name" in im.elf|im|bootin.elf) p=${entry%/comm}; echo PROCESS "$p" "$name"; '
                     'cat "$p/maps"; for thread in "$p"/task/[0-9]*; do echo THREAD "$thread"; '
                     'cat "$thread/comm" "$thread/wchan" "$thread/syscall" "$thread/stack"; done;; esac; done')
            try:
                output,rc=guest.run(inspect,25)
                (run/'frame-timeout-threads.txt').write_bytes(output)
                result['frame_timeout_threads_rc']=rc
            except Exception as inspection_error:
                result['serial_boundary_uncertain']=True
                result['frame_timeout_inspection_error']=str(inspection_error)
        elif isinstance(error,TimeoutError):
            result['serial_boundary_uncertain']=True
        if keys is not None:
            safe=b'Entering exception monitor.' not in guest.console.read_bytes() and not result.get('serial_boundary_uncertain',False)
            if safe:
                try:
                    keys.close()
                    result['input_owner_closed']=True
                except Exception as close_error:
                    result['input_owner_close_error']=str(close_error)
            else:
                result['input_owner_close_skipped']='guest exception or serial boundary uncertain; no new guest commands'
            keys=None
        try:
            guest.qmp('stop')
            guest.diagnose()
            guest.qmp('pmemsave', {'val': MPR_BACKING_RANGES[2][0], 'size': 0x5000,
                                  'filename': str((run / 'failure-capid-table.bin').resolve())})
            guest.qmp('pmemsave', {'val': 0x201053400, 'size': 0x8000,
                                  'filename': str((run / 'failure-monitor-ring.bin').resolve())})
            guest.qmp('pmemsave', {'val': LCD_RANGE[0], 'size': LCD_RANGE[1] - LCD_RANGE[0],
                                  'filename': str((run / 'failure-lcd.bin').resolve())})
            if result['app_command_attempted']:
                result['full_failure_ram']=preserve_failure_ram(guest,run)
        except Exception as diagnostic_error:
            result['diagnostic_error'] = str(diagnostic_error)
        raise
    finally:
        try:
            guest.close()
        finally:
            result['console_sha256'] = hashlib.sha256(guest.console.read_bytes()).hexdigest()
            (run / 'probe-result.json').write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main()
