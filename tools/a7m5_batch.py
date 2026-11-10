"""Build and content-check one original home+MENU batch; never starts a VM."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

from a7m5_assets import ROOT, PREPARED, build_cpio, digest
from a7m5_payloads import STATIC_PAYLOADS, STATIC_PAYLOAD_ROOT, AUDIO_OUT, CP_OUT
from a7m5_vm import DTC, bootargs, dts_text

OUT = ROOT/'runtime/research/ui-batch-build'
PROFILE = dict(app=True, display=True, functional_dmm=True, mp_resources=True,
               mpr_memory=True, dmm_audio=True)
MODULES = {
    'a7m5_virtual_input.ko': 'runtime/research/input-batch-impl/module/a7m5_virtual_input.ko',
    'a7m5_dmm_audio.ko': AUDIO_OUT + '/module/a7m5_dmm_audio.ko',
    'a7m5_display_control.ko': 'runtime/research/display-control-impl/module/a7m5_display_control.ko',
    'a7m5_ui_setup.ko': 'runtime/research/ui-setup-native-impl/module/a7m5_ui_setup.ko',
    'a7m5_cp_capid.ko': CP_OUT + '/module/a7m5_cp_capid.ko',
    'a7m5_tee_transport.ko': 'runtime/research/tee-transport-impl/module/a7m5_tee_transport.ko',
}


def planned_dtb(initrd=None):
    OUT.mkdir(parents=True, exist_ok=True)
    initrd = Path(initrd) if initrd else PREPARED/'root.cpio'
    size = initrd.stat().st_size
    arguments = bootargs(size, **PROFILE)
    if any(token in arguments.split() for token in ['memrsv=0x402000@0x222000000:uc','memrsv=0x402000@0x224000000:uc']):
        raise ValueError('stale fixed audio reservation in kernel-owned page profile')
    source, image = OUT/'planned-board.dts', OUT/'planned-board.dtb'
    source.write_text(dts_text(arguments, size, app=True))
    subprocess.run([str(DTC),'-q','-I','dts','-O','dtb','-o',str(image),str(source)],check=True)
    return image


def prepare_launch_root(generation):
    if shutil.disk_usage(OUT).free < 4 << 30:
        raise RuntimeError('independent launch root requires 4 GiB free')
    destination = OUT/('launch-%u' % generation)
    root, image = destination/'root', destination/'root.cpio'
    shutil.copytree(PREPARED/'root',root,symlinks=True)
    for parent in [root/'usr',root/'usr/kmod',root/'dev']:
        if parent.is_symlink() or not parent.is_dir():
            raise ValueError('launch destination parent is indirect: '+str(parent))
    copies = {}
    for name, relative in MODULES.items():
        source, target = ROOT/relative, root/'usr/kmod'/name
        if target.exists() or target.is_symlink():
            raise ValueError('unexpected preexisting experimental module: '+str(target))
        shutil.copyfile(source,target)
        if digest(source)!=digest(target) or source.stat().st_ino==target.stat().st_ino:
            raise RuntimeError('independent module copy/readback failed')
        copies['usr/kmod/'+name] = dict(source=relative,sha256=digest(target),bytes=target.stat().st_size)
    payload_dir=root/STATIC_PAYLOAD_ROOT
    if payload_dir.exists() or payload_dir.is_symlink():
        raise ValueError('unexpected or indirect launch payload directory')
    payload_dir.mkdir(parents=True)
    for name,relative in STATIC_PAYLOADS.items():
        source,target=ROOT/relative,payload_dir/name
        shutil.copyfile(source,target)
        if digest(source)!=digest(target) or source.stat().st_ino==target.stat().st_ino:
            raise RuntimeError('independent payload copy/readback failed: '+name)
        copies[STATIC_PAYLOAD_ROOT+'/'+name]=dict(source=relative,sha256=digest(target),bytes=target.stat().st_size)
    # fakeroot recreates these nodes for newc; remove only the copied host placeholders.
    for name in ['console','null','ttyS0']:
        (root/'dev'/name).unlink(missing_ok=True)
    build_cpio(root,image)
    for name, item in copies.items():
        with image.open('rb') as stream:
            result = subprocess.run(['cpio','-i','--to-stdout','--quiet',name],stdin=stream,
                                    capture_output=True,check=True)
        import hashlib
        if len(result.stdout)!=item['bytes'] or hashlib.sha256(result.stdout).hexdigest()!=item['sha256']:
            raise RuntimeError('actual newc module readback failed: '+name)
    return root,image,copies


def build_batch():
    host_tmp = ROOT/'runtime/tmp'
    host_tmp.mkdir(parents=True,exist_ok=True)
    os.environ['TMPDIR'] = str(host_tmp)
    OUT.mkdir(parents=True,exist_ok=True)
    history=OUT/'history'; history.mkdir(exist_ok=True)
    if (OUT/'build-log.json').exists():
        shutil.copyfile(OUT/'build-log.json',history/('batch-%04u.json'%len(list(history.glob('batch-*.json')))))
    (ROOT/'validation/ui-batch-build.json').write_text(json.dumps({'status':'running','vm_started':False})+'\n')
    generation = time.time_ns()
    records = []
    def run(command):
        started = time.monotonic()
        result = subprocess.run(command,cwd=ROOT,text=True,capture_output=True)
        records.append(dict(command=command,returncode=result.returncode,seconds=time.monotonic()-started,
                            stdout=result.stdout,stderr=result.stderr))
        status = 'failed' if result.returncode else 'running'
        (OUT/'build-log.json').write_text(json.dumps(dict(status=status,commands=records),indent=2)+'\n')
        if result.returncode:
            raise RuntimeError('batch command failed: '+' '.join(command))
    for command in [
        ['python3','-B','source/services/virtual-input/build.py','--status-qid','0x807a0060'],
        ['python3','-B','source/input/build.py'],
        ['python3','-B','source/services/dmm-audio/build.py'],
        ['python3','-B','source/services/display-control/build.py'],
        ['python3','-B','source/services/ui-setup/build.py'],
        ['python3','-B','source/services/backup-memory/build.py'],
        ['python3','-B','source/services/tee-transport/build.py'],
        ['python3','-B','source/services/cp-capid/build.py'],
        ['python3','-B','source/bootstrap/build.py'],
        ['python3','-B','source/bootstrap/virtual_version.py','--compat-version','2.00',
         '--output',str(ROOT/'runtime/research/virtual-version')],
        ['make','-C','source/ui','test','all'],
        ['make','-C','source/display','all'],
    ]:
        run(command)
    root,image,copies = prepare_launch_root(generation)
    dtb = planned_dtb(image)
    kernel = PREPARED/'imports/dev/vmlinux.bin'
    for command in [
        ['python3','-B','source/services/dmm-audio/build.py','--verify-launch-root',str(root),
         '--kernel',str(kernel),'--dtb',str(dtb)],
        ['python3','-B','source/services/display-control/build.py','--verify-launch-root',str(root),
         '--kernel',str(kernel)],
        ['python3','-B','source/services/cp-capid/build.py','--verify-launch-root',str(root),
         '--kernel',str(kernel),'--dtb',str(dtb),'--dmm-audio-profile','functional-audio-unit063a-v1',
         '--display-profile','display-control-ui-v1','--display-generation',str(generation),
         '--display-info-profile','virtual-vdf-info-v1','--imaging-profile','virtual-ui-imaging-config-v1',
         '--cec-profile','virtual-ui-cec-power-v1','--cec-initial-power','0',
         '--release-profile','virtual-ui-release-lock-accept-v1',
         '--selector-profile','virtual-ui-selector4037-v1',
         '--cold-profile','virtual-cold-stage0-normal-v1','--cold-boot-words',
         ','.join(str(field['raw']) for field in json.loads((ROOT/'source/bootstrap/cold-ui-boot.json').read_text())['fields']),
         '--mp-profile','virtual-ui-sparse-models-v1','--mp-boot-byte','0'],
        ['python3','-B','tests/display/run.py'],
        ['python3','-B','tests/input/run.py'],
        ['python3','-B','-m','pytest','tests','-q','--color=no'],
    ]:
        run(command)
    receipt_paths = [
        'runtime/research/input-batch-impl/build-receipt.json',
        AUDIO_OUT + '/build-receipt.json',
        'runtime/research/display-control-impl/build-receipt.json',
        'runtime/research/ui-setup-native-impl/build-receipt.json',
        'runtime/research/backup-memory-impl/build-receipt.json',
        'runtime/research/tee-transport-impl/build-receipt.json',
        CP_OUT + '/build-receipt.json',
        'runtime/research/bootstrap/build.json', 'runtime/research/input-build/build.json',
        'runtime/research/virtual-version/version.json',
        'runtime/research/display-build/validation.json',
    ]
    result = dict(status='passed',generation=generation,dtb=str(dtb.relative_to(ROOT)),dtb_sha256=digest(dtb),
                  launch_root=str(root.relative_to(ROOT)),initrd=str(image.relative_to(ROOT)),
                  initrd_sha256=digest(image),module_copies=copies,profile=PROFILE,commands=records,
                  receipts={name:digest(ROOT/name) for name in receipt_paths},vm_started=False,
                  original_ap_verified=False,original_lcd_verified=False,original_menu_verified=False)
    text = json.dumps(result,indent=2)+'\n'
    (OUT/'build-result.json').write_text(text)
    (ROOT/'validation/ui-batch-build.json').write_text(text)
    return result


def main():
    if len(sys.argv)!=2 or sys.argv[1]!='build':
        raise SystemExit('usage: python3 -B tools/a7m5_batch.py build')
    try:
        result = build_batch()
    except Exception as error:
        log=OUT/'build-log.json'
        record=json.loads(log.read_text()) if log.exists() else {'commands':[]}
        record.update(status='failed',error=repr(error),vm_started=False)
        text=json.dumps(record,indent=2)+'\n'
        log.write_text(text)
        (ROOT/'validation/ui-batch-build.json').write_text(text)
        raise
    print('A7M5_UI_BATCH_BUILD_PASS',result['dtb_sha256'])


if __name__=='__main__':
    main()
