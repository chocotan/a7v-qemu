import re,sys
def load(path):
    ins={}
    for line in open(path,errors='replace'):
        m=re.match(r'^\s+([0-9a-f]+):\t(.*)$',line)
        if not m: continue
        a=int(m.group(1),16); body=m.group(2).split('//')[0]
        p=body.split('\t')
        if len(p)<2: p=body.split(None,1)
        ins[a]=(p[0].strip(), p[1].strip() if len(p)>1 else '')
    return ins
ins=load('evidence/libexpat-1.6.11.dis.txt')
tgt=int(sys.argv[1],16)
adrp={}
hits=[]
for a in sorted(ins):
    mn,ops=ins[a]
    if mn=='adrp':
        dst,imm=ops.split(','); adrp[dst.strip()]=int(imm.strip().lstrip('#'),0)&~0xfff
    elif mn in ('add','ldr') and '#' in ops:
        p=[x.strip() for x in ops.split(',')]
        if len(p)==3 and p[1] in adrp:
            off=p[2].lstrip('#')
            if off.startswith('0x'):
                if adrp[p[1]]+int(off,16)==tgt: hits.append(a)
for h in hits: print(hex(h), ins[h])
