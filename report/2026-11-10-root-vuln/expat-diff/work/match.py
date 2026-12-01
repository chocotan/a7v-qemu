import re, subprocess, sys, json, collections
sys.path.insert(0,'work')
from fdes import fdes

def parse_dis(path):
    ins = {}
    cur = None
    for line in open(path, errors='replace'):
        m = re.match(r'^\s+([0-9a-f]+):\t(.*)$', line)
        if not m: continue
        a = int(m.group(1),16); body = m.group(2)
        body = body.split('//')[0].strip()
        parts = body.split('\t')
        if len(parts) < 2:
            parts = body.split(None,1)
        mn = parts[0].strip()
        ops = parts[1].strip() if len(parts)>1 else ''
        ops = re.sub(r'<[^>]*>','',ops).strip()
        ins[a] = (mn, ops)
    return ins

def features(ins, ranges):
    """per function: calls, coderefs, imms, size"""
    import bisect
    starts = [a for a,b,s in ranges]
    feats = {}
    for a,b,s in ranges:
        calls=set(); refs=set(); imms=set()
        adrp={}
        for addr in range(a,b,4):
            if addr not in ins: continue
            mn,ops = ins[addr]
            if mn in ('bl','b') and ops:
                t = ops.split(',')[0].strip()
                if re.match(r'^[0-9a-f]+$',t):
                    ti=int(t,16)
                    if mn=='bl': calls.add(ti)
            if mn=='adrp' and '#' in ops:
                dst,imm = ops.split(',')
                try: adrp[dst.strip()] = int(imm.strip().lstrip('#'),0) & ~0xfff
                except: pass
            if mn=='add' and '#' in ops and ops.count(',')==2:
                p = [x.strip() for x in ops.split(',')]
                if p[1] in adrp:
                    off = p[2].lstrip('#')
                    if off.startswith('0x'):
                        refs.add(adrp[p[1]]+int(off,16))
            if mn in ('mov','movz','cmp','cmn','sub','subs','adds','add','orr','and','tst','csel','ccmp'):
                for tok in ops.split(','):
                    tok=tok.strip()
                    if tok.startswith('#'):
                        try: imms.add(int(tok[1:],0))
                        except: pass
        feats[a]=(calls,refs,imms,s)
    return feats

FW='/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libexpat.so.1.6.11'
REF='work/build/libexpat-2.2.9.so'
fwr = fdes(FW); refr = fdes(REF)
fwi = parse_dis('evidence/libexpat-1.6.11.dis.txt')
refi = parse_dis('evidence/ref-2.2.9.dis.txt')
fwf = features(fwi, fwr); reff = features(refi, refr)
# names
names={}
for line in subprocess.run(['aarch64-linux-gnu-nm','-S','--defined-only',REF],capture_output=True,text=True).stdout.splitlines():
    p=line.split()
    if len(p)==4 and p[2] in 'tT':
        names[int(p[0],16)] = p[3]
known={}  # fw addr -> name
for a,b,s in fwr:
    pass
# seed by exported dynsym
dyn={}
for line in subprocess.run(['aarch64-linux-gnu-nm','-D','--defined-only',FW],capture_output=True,text=True).stdout.splitlines():
    p=line.split()
    if len(p)==3: dyn[int(p[0],16)]=p[2]
seed={}
for a,n in dyn.items():
    if a in fwf and n in names.values():
        seed[a]=n
# ref addr by name
name2ref={v:k for k,v in names.items()}
match={a:seed[a] for a in seed}
used_ref={name2ref[n] for n in match.values()}
fw_refs = {a: feats for a,feats in fwf.items()}
print('seed matched', len(match), file=sys.stderr)
for it in range(12):
    votes=collections.defaultdict(collections.Counter)
    for fa,(calls,refs,imms,size) in fwf.items():
        if fa in match: continue
        for ca in calls|refs:
            if ca in match:
                cn = match[ca]
                # find ref functions that call/ref cn
                for ra,(rc,rr,ri,rs) in reff.items():
                    if ra in used_ref: continue
                    if ra in names and cn in {names.get(x) for x in rc|rr if x in names}:
                        votes[fa][ra]+=1
        # size prior
        best=None
        for ra,rc in votes[fa].items():
            pass
    # add size similarity votes for candidates
    newm={}
    for fa,c in votes.items():
        cands=[]
        for ra,v in c.items():
            if ra in used_ref or ra not in names: continue
            rs=reff[ra][3]; fs=fwf[fa][3]
            ratio=min(rs,fs)/max(rs,fs)
            score=v*2 + ratio*3
            cands.append((score,v,ratio,ra))
        if not cands: continue
        cands.sort(reverse=True)
        if len(cands)==1 or cands[0][0] >= cands[1][0]*1.35:
            sc,v,ratio,ra=cands[0]
            if v>=1 and ratio>0.55:
                newm[fa]=names[ra]
    for fa,n in newm.items():
        match[fa]=n; used_ref.add(name2ref[n])
    print('iter',it,'new',len(newm),'total',len(match), file=sys.stderr)
    if not newm: break
json.dump({hex(k):{'name':v,'size':fwf[k][3]} for k,v in match.items()}, open('work/match.json','w'), indent=0)
for a,n in sorted(match.items()):
    print(hex(a), fwf[a][3], n)
