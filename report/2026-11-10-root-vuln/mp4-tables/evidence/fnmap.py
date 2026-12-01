#!/usr/bin/env python3
import bisect, sys
rngs=[]
for l in open(__file__.rsplit('/',1)[0]+'/fde_ranges.txt'):
    p=l.split()
    if len(p)==2: rngs.append((int(p[0],16),int(p[1],16)))
rngs.sort()
starts=[r[0] for r in rngs]
def find(v):
    i=bisect.bisect_right(starts,v)-1
    if i<0: return None
    a,b=rngs[i]
    return (a,b) if a<=v<b else None
if __name__=='__main__':
    for t in sys.argv[1:]:
        v=int(t,16); r=find(v)
        print(f"{t} -> {hex(r[0])}..{hex(r[1])} size={r[1]-r[0]}" if r else f"{t} -> none")
