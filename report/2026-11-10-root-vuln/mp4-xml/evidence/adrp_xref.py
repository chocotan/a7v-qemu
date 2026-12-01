import re,sys
rx=re.compile(r'^\s*([0-9a-f]+):\s+[0-9a-f ]+\t(.*)$')
ins=[]
for line in open(sys.argv[1]):
    m=rx.match(line)
    if m: ins.append((int(m.group(1),16),m.group(2).strip()))
targets=set()
for a in sys.argv[2:]:
    targets.add(int(a,16) if a.startswith('0x') else int(a,16))
# adrp reg page, then add reg, reg, #off within 6 insns
res={t:[] for t in targets}
for i,(addr,t) in enumerate(ins):
    m=re.match(r'adrp\s+(x\d+),\s+(?:0x)?([0-9a-f]+)',t)
    if not m: continue
    reg=m.group(1); page=int(m.group(2),16)
    for j in range(i+1,min(i+8,len(ins))):
        a2,t2=ins[j]
        m2=re.match(r'add\s+(\w+),\s+'+reg+r',\s+#(0x[0-9a-f]+)',t2)
        if m2 and m2.group(1)==reg:
            off=int(m2.group(2),16); va=page+off
            if va in targets: res[va].append(addr)
            break
        if re.match(r'(bl|b|ret)\b',t2) or (re.match(r'(ldr|str|adrp)\s+'+reg+r'\b',t2)): break
for t in sorted(res):
    print(f"{t:#x}: "+", ".join(f"{a:#x}" for a in res[t]))
