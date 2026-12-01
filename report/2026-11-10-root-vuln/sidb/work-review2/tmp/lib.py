import subprocess,re,json,os
P='/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so'
DATA=open(P,'rb').read()
SEG=[(0,0x40e6e8,0,0x40e6e8),(0x41ebe0,0x41ebe0+0x7a8c4,0x40ebe0,0x40ebe0+0x7a8c4)]
def foff(va):
    for s,e,fs,fe in SEG:
        if s<=va<e: return fs+(va-s)
    # bss/no-file
    return None
_syms=None
def syms():
    global _syms
    if _syms: return _syms
    out=subprocess.run(['readelf','-WsW',P],capture_output=True,text=True).stdout
    t={};sz={}
    for l in out.splitlines():
        f=l.split()
        if len(f)>=8 and f[3]=='FUNC':
            try:
                a=int(f[1],16);n=int(f[2]);nm=f[7]
            except: continue
            if a: t[a]=nm; sz[a]=n
    _syms=(t,sz)
    return _syms
def name_of(a):
    t,sz=syms()
    if a in t: return t[a]
    # find containing
    best=None
    for s,n in sz.items():
        if s<=a<s+n:
            if best is None or s>best[0]: best=(s,a-s,t[s])
    return f"{best[2]}+0x{best[1]:x}" if best else None
def relocs_plt():
    out=subprocess.run(['readelf','-rW',P],capture_output=True,text=True).stdout
    lines=out.splitlines(); i=[n for n,l in enumerate(lines) if ".rela.plt" in l][0]+1
    r=[]
    for l in lines[i:]:
        f=l.split()
        if len(f)<5 or not f[0].startswith('0'): continue
        if f[2]!='R_AARCH64_JUMP_SLOT': break
        r.append((int(f[0],16),f[4]))
    return r
def pltmap():
    return {0x8c860+i*16:(i,off,s) for i,(off,s) in enumerate(relocs_plt())}
