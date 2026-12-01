import subprocess,sys,re,struct
BIN='final/a7m5-qemu/runtime/original-usr/lib/libmpr.so'
# parse .text
out=subprocess.run(['aarch64-linux-gnu-objdump','-d','--no-show-raw-insn',BIN],capture_output=True,text=True).stdout
# build list of (addr, mnemonic, ops)
insns=[]
for line in out.splitlines():
    m=re.match(r'^\s+([0-9a-f]+):\s+(\S+)\s*(.*)$',line)
    if m:
        insns.append((int(m.group(1),16),m.group(2),m.group(3)))
idx={a:i for i,(a,_,_) in enumerate(insns)}
# track adrp reg->page per function-ish window
targets={}
for i,(a,mn,ops) in enumerate(insns):
    if mn=='adrp':
        r,imm=ops.split(',')
        r=r.strip(); imm=int(imm.strip().split()[0],16)
        # look ahead up to 6 insns for add with same reg
        for j in range(i+1,min(i+7,len(insns))):
            a2,mn2,ops2=insns[j]
            if mn2=='add' and ops2.startswith(r+','):
                parts=[p.strip() for p in ops2.split(',')]
                if len(parts)==3:
                    try: lo=int(parts[2].split()[0].lstrip('#'),16)
                    except: continue
                    va=imm+lo
                    targets.setdefault(va,[]).append((a,r))
                break
            if mn2=='ldr' and ops2.startswith(r+','):
                # adrp+ldr pattern: [x, #lo]
                mm=re.search(r'#(0x[0-9a-f]+|\d+)\]',ops2)
                if mm:
                    va=imm+int(mm.group(1).split()[0],16)
                    targets.setdefault(va,[]).append((a,r))
                break
want=[int(x,16) for x in sys.argv[1:]]
for w in want:
    print(hex(w), '->', [hex(t[0]) for t in targets.get(w,[])])
