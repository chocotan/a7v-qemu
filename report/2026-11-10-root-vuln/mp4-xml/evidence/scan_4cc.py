import re,sys
rx=re.compile(r'^\s*([0-9a-f]+):\s+[0-9a-f ]+\t(.*)$')
ins=[]
for line in open(sys.argv[1]):
    m=rx.match(line)
    if m: ins.append((int(m.group(1),16),m.group(2).strip()))
const={}
for i,(addr,t) in enumerate(ins):
    m=None if t.startswith('movk') else re.match(r'mov[z]?\s+(w\d+),\s+#(0x[0-9a-f]+)(?:,\s*lsl #(\d+))?',t)
    if m:
        r=m.group(1); const[r]=(int(m.group(2),16)<<int(m.group(3) or 0),addr); continue
    m=re.match(r'movk\s+(w\d+),\s+#(0x[0-9a-f]+),\s*lsl #(\d+)',t)
    if m:
        r=m.group(1); old,oa=const.get(r,(0,addr)); const[r]=(old|(int(m.group(2),16)<<int(m.group(3))),oa); continue
    m=re.match(r'(?:mov|orr)\s+(w\d+),\s+(w\d+)',t)
    if m and m.group(2) in const:
        const[m.group(1)]=const[m.group(2)]; continue
    for r,(v,oa) in list(const.items()):
        if re.search(r'\b'+r+r'\b',t):
            bs=v.to_bytes(4,'big')
            if 0x20202020<=v<=0x7e7e7e7e and all(0x20<=c<0x7f for c in bs):
                print(f"{oa:08x} {bs.decode()} use@{addr:08x}: {t}")
            const.pop(r,None)
