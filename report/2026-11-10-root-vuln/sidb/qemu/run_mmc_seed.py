#!/usr/bin/env python3
"""File-backend Fsys run: EXISTMEDIADRIVER=0 plus a FAT32 /image_mmca.

The media image is delivered compressed over the verified chunk channel, then
the original Fsys is asked to mount /dev/mmca and read the injected database.
"""
import base64
import gzip
import hashlib
import json
import os
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from a7m5_vm import Guest  # noqa: E402

D = ROOT / 'runtime/research/sd-sidb-budget-20261111'
SD = ROOT / 'runtime/research/sd-sidb-validation/sd-1g-two-partition-rce.img'
PROBE = Path(os.environ.get('A7M5_PROBE_BIN', str(D / 'sd-fsys-probe-flags0')))
OBS = Path(os.environ.get('A7M5_OBS_SO', str(D / 'sd-ap-observe-mmc.so')))
BACKUP = ROOT / 'runtime/research/backup-memory-impl-copy/kernel-build/a7m5_backup_memory.ko'
MEDIA = Path(os.environ.get('A7M5_MEDIA_FILE', str(D / 'image_mmca-rce.fat')))
SUFFIX = os.environ.get('A7M5_PROBE_SUFFIX', '/PRIVATE/DATABASE/DATABASE.BIN')
GUEST = '/a7m5-ui'

INSMOD = ('insmod /kmod/devno.ko && insmod /usr/kmod/ldec.ko && '
          'insmod /usr/kmod/osal_utm.ko && insmod /usr/kmod/osal_uipc.ko && '
          'insmod /usr/kmod/uipcpub-if.ko && insmod /usr/kmod/utimer.ko && '
          f'insmod {GUEST}/a7m5_backup_memory.ko seed_indctr=1 seed_setup=1 seed_media=1 serve_sync=1 && '
          'insmod /usr/kmod/mmc_core.ko && insmod /usr/kmod/sd_mod.ko && insmod /usr/kmod/mmc_drv.ko && '
          'insmod /usr/kmod/mcmn_drv.ko')

TAG = 'filebe-' + time.strftime('%Y%m%d-%H%M%S') + '-' + str(time.time_ns() % 1000000)
run = ROOT / 'runtime/runs' / TAG
print('EVIDENCE=' + str(run), flush=True)
guest = Guest(run, app=True, minimal_sd=True, sd_image=SD)
result = {'guest_ready': False, 'payloads': [], 'commands': [],
          'backend': 'file', 'fsys_mount_verified': False, 'db_read_verified': False}
rc = 1


def push(name, raw, step=512):
    want = hashlib.sha256(raw).hexdigest()
    blob = base64.b64encode(gzip.compress(raw, 9)).decode('ascii')
    for attempt in range(1, 4):
        guest.run(f'rm -f {GUEST}/{name}.b64 {GUEST}/{name}.gz && mkdir -p {GUEST}', 60)
        sent = 0
        settled = True
        for i in range(0, len(blob), step):
            part = blob[i:i + step]
            target = sent + len(part) + 1
            out, st = guest.run(f"cat >> {GUEST}/{name}.b64 <<'B64CHUNK'\n{part}\nB64CHUNK\n"
                                f"/bin/busybox wc -c < {GUEST}/{name}.b64", 180)
            nums = [l.strip() for l in out.decode('utf-8', 'replace').splitlines() if l.strip().isdigit()]
            got = int(nums[-1]) if nums else -1
            if st or got != target:
                result.setdefault('chunk_mismatch', []).append(
                    {'name': name, 'attempt': attempt, 'offset': i, 'want': target, 'got': got})
                settled = False
                break
            sent = target
        if not settled:
            continue
        out, st = guest.run(f'/usr/bin/openssl base64 -d -out {GUEST}/{name}.gz < {GUEST}/{name}.b64 && '
                            f'/bin/gzip -df {GUEST}/{name}.gz && rm -f {GUEST}/{name}.b64 && '
                            f'/usr/bin/openssl dgst -sha256 {GUEST}/{name}', 180)
        text = out.decode('utf-8', 'replace')
        (run / f'{name}.readback-{attempt}.txt').write_bytes(out)
        if st == 0 and want in text:
            result['payloads'].append({'name': name, 'sha256': want, 'bytes': len(raw), 'attempt': attempt})
            return
    raise RuntimeError(f'{name} guest sha256 mismatch, want {want}')


try:
    guest.wait_ready(120)
    result['guest_ready'] = True
    time.sleep(4)
    push('a7m5_backup_memory.ko', BACKUP.read_bytes())
    push('sd-ap-observe-mmc.so', OBS.read_bytes())
    push('sd-fsys-probe-file', PROBE.read_bytes())
    push('image_mmca', MEDIA.read_bytes())

    output, status = guest.run(f'cp {GUEST}/image_mmca /image_mmca && '
                               f'/usr/bin/openssl dgst -sha256 /image_mmca && ls -l /image_mmca', 300)
    (run / 'image_mmca.txt').write_bytes(output)
    result['commands'].append({'command': 'place /image_mmca', 'returncode': status})
    if status or hashlib.sha256(MEDIA.read_bytes()).hexdigest() not in output.decode('utf-8', 'replace'):
        raise RuntimeError('image_mmca placement or readback failed')

    output, status = guest.run(INSMOD, 180)
    (run / 'insmod.txt').write_bytes(output)
    result['commands'].append({'command': 'insmod chain (original order)', 'returncode': status})
    if status:
        raise RuntimeError('module chain failed rc=' + str(status))

    probe = (f'chmod 755 {GUEST}/sd-fsys-probe-file && '
             + (f"A7M5_MEDIA_DRIVER={os.environ['A7M5_MEDIA_DRIVER']} "
                if os.environ.get('A7M5_MEDIA_DRIVER') else '')
             + f'A7M5_SD_MMC_CONFIG=1 LD_PRELOAD={GUEST}/sd-ap-observe-mmc.so '
             f'{GUEST}/sd-fsys-probe-file {SUFFIX}; echo PROBE_RC=$?')
    output, status = guest.run(probe, 240)
    (run / 'sd-fsys-probe.txt').write_bytes(output)
    text = output.decode('utf-8', 'replace')
    result['commands'].append({'command': 'sd-fsys-probe file backend', 'returncode': status})
    result['probe_stdout'] = text
    result['fsys_mount_verified'] = 'SD_FSYS_READBACK_PASS' in text
    result['db_read_verified'] = 'SD_FSYS_READ rc=' in text and 'bytes=' in text
    result['mount_rc_line'] = next((l for l in text.splitlines() if l.startswith('SD_FSYS_MOUNT')), None)
    result['open_rc_line'] = next((l for l in text.splitlines() if l.startswith('SD_FSYS_OPEN')), None)
    rc = 0 if result['fsys_mount_verified'] else 1
    print(text, flush=True)
except (RuntimeError, TimeoutError) as error:
    result['error'] = str(error)
    print(str(error), file=sys.stderr, flush=True)
finally:
    try:
        guest.close()
    except (RuntimeError, OSError) as error:
        result['shutdown_error'] = str(error)
        rc = 1
    finally:
        (run / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
raise SystemExit(rc)
