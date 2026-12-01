#!/usr/bin/env python3
import sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from a7m5_vm import Guest
SD = ROOT / 'runtime/research/sd-sidb-validation/sd-1g-two-partition-rce.img'
tag = 'guest-id-' + time.strftime('%Y%m%d-%H%M%S') + '-' + str(time.time_ns() % 1000000)
run = ROOT / 'runtime/runs' / tag
print('EVIDENCE=' + str(run), flush=True)
g = Guest(run, app=True, minimal_sd=True, sd_image=SD)
out = {}
try:
    g.wait_ready(120)
    print('READY', flush=True)
    for cmd in ('/bin/sh -c "id; echo UID=$UID; uname -a; echo GUEST_SYSTEM_OK"',):
        o, rc = g.run(cmd, 60)
        out[cmd] = {'rc': rc, 'out': o.decode('utf-8', 'replace')}
        print(out[cmd]['out'], flush=True)
finally:
    g.close()
    (run / 'guest-id.json').write_text(__import__('json').dumps(out, indent=2))
print('DONE', run, flush=True)
