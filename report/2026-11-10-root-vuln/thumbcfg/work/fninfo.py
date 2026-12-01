import json,sys,bisect
d=json.load(open('/home/choco/Downloads/20261009sony7c2/final/a7m5-re/report/2026-11-10-root-vuln/thumbcfg/work/functions.json'))
fs=sorted(d['functions'], key=lambda f:f['address'])
starts=[f['address'] for f in fs]
for a in sys.argv[1:]:
    a=int(a,0); i=bisect.bisect_right(starts,a)-1
    f=fs[i]
    print('%#x -> %s %#x size %#x (off +%#x) end %#x'%(a,f['name'],f['address'],f['size'],a-f['address'],f['address']+f['size']))
