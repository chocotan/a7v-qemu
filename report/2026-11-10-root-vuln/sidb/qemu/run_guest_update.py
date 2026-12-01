#!/usr/bin/env python3
import base64,gzip,hashlib,json,os,time,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]; sys.path.insert(0,str(ROOT/'tools'))
from a7m5_vm import Guest
BIN=Path(__file__).resolve().parent/'guest_update_exploit'
SD=ROOT/'runtime/research/sd-sidb-validation/sd-1g-two-partition-rce.img'
tag='guest-update-'+time.strftime('%Y%m%d-%H%M%S')+'-'+str(time.time_ns()%1000000)
run=ROOT/'runtime/runs'/tag; print('EVIDENCE='+str(run),flush=True)
g=Guest(run,app=True,minimal_sd=True,sd_image=SD); out={}
try:
 g.wait_ready(120); print('READY',flush=True)
 raw=BIN.read_bytes(); blob=base64.b64encode(gzip.compress(raw,9)).decode()
 g.run('mkdir -p /a7m5-ui && rm -f /a7m5-ui/gg.b64 /a7m5-ui/gg.gz',30)
 sent=0; step=400
 for i in range(0,len(blob),step):
  part=blob[i:i+step]; target=sent+len(part)+1
  o,rc=g.run("cat >> /a7m5-ui/gg.b64 <<'B64'\n"+part+"\nB64\n/bin/busybox wc -c < /a7m5-ui/gg.b64",60)
  nums=[x.strip() for x in o.decode('utf-8','replace').splitlines() if x.strip().isdigit()]
  got=int(nums[-1]) if nums else -1
  if rc or got!=target: raise RuntimeError(f'chunk {i} want {target} got {got} rc {rc}')
  sent=target
 o,rc=g.run('cd /a7m5-ui && /usr/bin/openssl base64 -d -out gg.gz < gg.b64 && /bin/gzip -df gg.gz && chmod 755 gg && /usr/bin/openssl dgst -sha256 gg',60)
 print(o.decode('utf-8','replace')); out['sha']=o.decode('utf-8','replace')
 o,rc=g.run('cd /a7m5-ui && LD_LIBRARY_PATH=/usr/lib:/usr/lib/aarch64-linux-gnu:/lib/aarch64-linux-gnu ./gg; echo GG_RC=$?',60)
 text=o.decode('utf-8','replace'); print(text,flush=True); out['run']={'rc':rc,'out':text}
finally:
 g.close(); (run/'guest-update.json').write_text(json.dumps(out,indent=2))
print('DONE',run,flush=True)
