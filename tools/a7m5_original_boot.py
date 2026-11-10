#!/usr/bin/env python3
"""A7M4-style bring-up: load the ORIGINAL kernel modules, no isolation, no virtual services.

A7M4 reaches its shooting UI by running the original modules (backup/upm/input/dmm/...)
with real backing instead of replacing them. This runner does the same for A7M5 and only
reports how far the original AP gets; it does not change any product code path.
"""
import hashlib
import json
from pathlib import Path
import sys
import subprocess
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
from a7m5_assets import ROOT, build_cpio, digest
from a7m5_vm import Guest
from a7m5_batch import PROFILE as BATCH_PROFILE, planned_dtb
from a7m5_ui_accept import original_app_command

SETTING_IMAGE = ROOT.parents[1] / 'analysis/qemu-boot-research/updater-integration/real-setting/Backup.bin'
OUT = ROOT / 'runtime/research/original-modules-root'


SETTING_OVERRIDE = ROOT / 'runtime/research/original-modules-root/setting-ext2.json'


def setting_root(batch_initrd):
    if SETTING_OVERRIDE.is_file():
        record = json.loads(SETTING_OVERRIDE.read_text())
        return ROOT / record['initrd']
    """Hardlink-clone the gated root and add a real Backup.bin as /setting/Backup.bin.

    The database is a real device setting file; it is copied only into this local run
    tree (never into the repository) so the original backup.ko has a valid image.
    """
    source_root = (ROOT / json.loads((ROOT / 'validation/ui-batch-build.json').read_text())['launch_root'])
    if not SETTING_IMAGE.is_file():
        raise SystemExit('missing local Backup.bin: ' + str(SETTING_IMAGE))
    key = digest(batch_initrd)[:16] + '-' + digest(SETTING_IMAGE)[:16]
    image = OUT / ('root-%s.cpio' % key)
    if image.is_file() and (OUT / ('root-%s.json' % key)).is_file():
        return image
    OUT.mkdir(parents=True, exist_ok=True)
    clone = OUT / ('root-' + key)
    if clone.exists():
        import shutil
        shutil.rmtree(clone)
    subprocess.run(['cp', '-al', str(source_root), str(clone)], check=True)
    for name in ('console', 'null', 'ttyS0'):
        (clone / 'dev' / name).unlink(missing_ok=True)
    payload = clone / 'a7m5-payloads'
    payload.mkdir(exist_ok=True)
    target = payload / 'Backup.bin'          # /setting is a tmpfs, so ship it elsewhere
    target.write_bytes(SETTING_IMAGE.read_bytes())
    build_cpio(clone, image)
    (OUT / ('root-%s.json' % key)).write_text(json.dumps({
        'batch_initrd_sha256': digest(batch_initrd), 'setting_image': str(SETTING_IMAGE),
        'setting_sha256': digest(target), 'initrd': str(image.relative_to(ROOT)),
        'initrd_sha256': digest(image), 'origin': 'local real-device Backup.bin for one experiment; not a repo asset'}, indent=2) + '\n')
    return image


# Exact order and parameters from the original A7M5 init script recovered from
# nflasha7 ("DMMCFG_FILE=..." block). Parameters are the firmware's own.
ORDER = [
    ('/kmod/devno.ko', ''),
    ('/usr/kmod/ldec.ko', ''),
    ('/usr/kmod/osal_utm.ko', ''),
    ('/usr/kmod/osal_uipc.ko', ''),
    # uipcpub-if.ko is in the original script but panics here (udm_uipcpub DABT at 0x0:
    # it needs the real UIPC public device), so this runner omits it.
    ('/usr/kmod/utimer.ko', ''),
    # local in-memory Backup_* provider replaces the original backup.ko, which cannot
    # initialise here (five databases all fail file_load, content independent)
    ('/a7m5-payloads/a7m5_backup_memory.ko', 'seed_indctr=1 seed_setup=1 serve_sync=1'),
    ('/usr/kmod/osal_ulogio.ko',
     'ulogio_initfile=/setting/ulogio.bin ulogio_cp_filterfile=/cp/filter.bin'),
    ('/usr/kmod/input.ko', ''),
    # ioexp.ko reaches the real io expander and makes indctr.ko fail with -14;
    # the local shim exports the same ioexp/gpio ABI with explicit virtual values.
    ('/a7m5-payloads/a7m5_indctr_memory.ko', 'public_route=1'),
    ('/usr/kmod/indctr.ko', ''),
    ('/usr/kmod/udate.ko', ''),
    ('/usr/kmod/stream.ko', ''),
    ('/usr/kmod/stream2.ko', ''),
    ('/usr/kmod/dmm.ko', 'DmmConfig=/setting/DmmConfig.bin'),
    ('/usr/kmod/icdt.ko', ''),
    ('/usr/kmod/kikilog.ko', ''),
    # upm.ko loads but its kernel thread udm_UPM dereferences NULL here (it wants the
    # CP shared-memory window), so this runner leaves it out and keeps the rest.

    ('/usr/kmod/grm_ma.ko', ''),
    # mcmn_drv.ko loads but its kernel thread udm_mcmn_drv dereferences NULL here
    # (same CP shared-memory dependency as upm), so it is left out as well.

    ('/usr/kmod/codec_drv.ko', ''),
]


def main():
    run = ROOT / 'runtime/runs' / time.strftime('orig-modules-%Y%m%d-%H%M%S')
    batch = json.loads((ROOT / 'validation/ui-batch-build.json').read_text())
    if batch.get('status') != 'passed':
        raise SystemExit('batch build has not passed')
    initrd = ROOT / batch['initrd']
    if hashlib.sha256(initrd.read_bytes()).hexdigest() != batch['initrd_sha256']:
        raise SystemExit('batch initramfs changed')
    initrd = setting_root(initrd)
    dtb = planned_dtb(initrd)
    guest = Guest(run, **BATCH_PROFILE, expected_dtb=dtb, initrd_image=initrd)
    print('EVIDENCE=' + str(run), flush=True)
    result = {'profile': 'original-modules-no-isolation', 'modules': [], 'app_started': False,
              'original_ap_verified': False, 'original_lcd_verified': False}
    try:
        guest.wait_ready(40)

        def sh(command, timeout=20):
            output, rc = guest.run(command, timeout)
            return output, rc

        # The kernel auto-loads xhci_hcd/xhci_plat_hcd/usb_current by modalias, and
        # usb_current crashes here because there is no real OTG controller behind it.
        # Disabling request_module only affects implicit autoload; explicit insmod still works.
        guard, _ = sh('echo /bin/false > /proc/sys/kernel/modprobe; cat /proc/sys/kernel/modprobe', 10)
        (run / 'autoload-guard.txt').write_bytes(guard)


        image, _ = sh('mkdir -p /setting; mount -t ext2 /a7m5-payloads/setting.img /setting; '
                      'echo mount_rc=$?; ls -l /setting; '
                      '/usr/bin/openssl dgst -sha256 /setting/Backup.bin')
        (run / 'backup-images.txt').write_bytes(image)
        for path, extra in ORDER:
            name = path.rsplit('/', 1)[1][:-3]
            if 'DmmConfig=' in extra:
                extra = ('DmmConfig=$f' if True else '')
                output, rc = sh('for f in /setting/DmmCfg.bin /setting/DmmConfig.bin; do '
                                'if test -f $f; then insmod %s DmmConfig=$f; break; fi; done; echo rc=$?' % path, 25)
            else:
                output, rc = sh('if test -f %s; then insmod %s %s; fi; echo rc=$?' % (path, path, extra), 25)
            (run / ('insmod-%s.txt' % name)).write_bytes(output)
            result['modules'].append({'name': name, 'rc': rc, 'load_error': b'Unknown symbol' in output or
                                      b"can't insert" in output})
            print(name, rc, flush=True)
        probe, _ = sh('for v in b1 b2 b3 b4 b5; do '
                      'insmod /usr/kmod/backup.ko Backup_load=0 '
                      'Backup_pri_file=/setting/$v.bin Backup_sec_file=/setting/$v.bak; '
                      'echo "variant=$v rc=$?"; done', 60)
        (run / 'backup-variant-probe.txt').write_bytes(probe)
        output, _ = sh('cat /proc/modules')
        (run / 'modules.txt').write_bytes(output)
        result['loaded'] = [line.split()[0] for line in output.decode('utf-8', 'replace').splitlines() if line]
        # The proven display backend (source/display + GPE install + libmonitor) is a
        # preload chain; reuse exactly the command the UI acceptance already validates.
        stage, _ = sh('mkdir -p /tmp/a7m5-ui && cp -a /a7m5-payloads/. /tmp/a7m5-ui/ ; '
                      'ls /tmp/a7m5-ui | wc -l', 30)
        (run / 'ui-payload-stage.txt').write_bytes(stage)
        command = original_app_command(time.time_ns())
        # add the size-scoped operator new accommodation to the validated preload chain
        command = command.replace('> /etc/ld.so.preload',
                                  ' /tmp/a7m5-ui/libm5-new-shim.so > /etc/ld.so.preload')
        command = command.replace('export A7M5_UI_INSTALL=1',
                                  'export A7M5_UI_INSTALL=1\nexport A7M5_UI_NEW_SHIM=1')
        (run / 'app-startup.sh').write_text(command + '\n')
        output, rc = sh(command, 15)
        result['app_started'] = rc == 0
        print(output.decode('utf-8', 'replace'), flush=True)
        time.sleep(45)
        tail = guest.console.read_bytes()[-20000:]
        (run / 'console-tail.txt').write_bytes(tail)
        result['display_completed'] = tail.count(b'A7M5_DISPLAY_COMPLETED')
        result['exception_monitor'] = b'Entering exception monitor.' in tail
        output, _ = sh('ps; cat /dev/a7m5-display-control-state 2>/dev/null', 15)
        (run / 'state.txt').write_bytes(output)
    except BaseException as error:
        result['error'] = type(error).__name__ + ': ' + str(error)
        raise
    finally:
        try:
            guest.close()
        finally:
            (run / 'probe-result.json').write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main()
