import struct, sys
from elfutil import img
I=img()
def desc(p):
    r=I.reloc_at.get(p)
    if r is None:
        if I.is_text(p): return f'rawTEXT {p:#x}'
        return f'{p:#x}'
    if I.is_text(r): return f'TEXT {r:#x}'
    s=I.cstr(r) if I.sec_of(r) else '?'
    if s.isprintable() and s: return f'str "{s[:64]}"'
    return f'ptr {r:#x}'
def rows(base,n=8,step=16):
    for row in range(-n,n):
        a=base+row*step
        raw=I.read(a,step)
        parts=[]
        for off in range(0,step,8):
            v=struct.unpack_from('<Q',raw,off)[0]
            parts.append(f'{a+off:#x}:{desc(a+off)}')
        print(' | '.join(parts))
if __name__=='__main__':
    rows(int(sys.argv[1],0), int(sys.argv[2]) if len(sys.argv)>2 else 8, int(sys.argv[3]) if len(sys.argv)>3 else 16)
