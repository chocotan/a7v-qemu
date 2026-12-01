import subprocess, json, sys
p='/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so'
out=subprocess.run(['readelf','-rW',p],capture_output=True,text=True).stdout
lines=out.splitlines()
i=[n for n,l in enumerate(lines) if ".rela.plt" in l][0]+1
ent=[]
for l in lines[i:]:
    f=l.split()
    if len(f)<5 or not f[0].startswith('0'): continue
    try: off=int(f[0],16)
    except: continue
    if f[2]!='R_AARCH64_JUMP_SLOT': break
    ent.append((off,f[4]))
# build dict plt->sym and off->sym
plt2sym={}
for n,(off,s) in enumerate(ent):
    plt2sym[0x8c860+n*16]=(n,off,s)
json.dump(plt2sym,open('plt2sym.json','w'))
print("entries",len(ent))
for a in [0x90ad0,0x91680,0x8ce20,0x92540,0x951c0,0x95cf0,0x94fe0,0x8cb40,0x8d240,0x8cba0,0x8e950,0x91b60,0x92250,0x92320,0x931d0,0x8ee10,0x8ee30,0x8e860,0x952f0,0x909f0,0x95b20,0x8f1c0,0xc5160,0x8f1c0]:
    print(hex(a), plt2sym.get(a))
