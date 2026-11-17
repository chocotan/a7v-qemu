import struct, bisect, os, pickle
from elfutil import img
CACHE='funcs.pkl'
def build():
    I=img()
    hdr=I.byname['.eh_frame_hdr']; d=hdr.data(); base=hdr['sh_addr']
    cnt=struct.unpack('<I', d[8:12])[0]
    tab=base+12
    raw=I.read(tab, cnt*8)
    arr=struct.unpack('<%di%di'%(cnt,cnt), raw)
    starts=arr[:cnt]; fdes=arr[cnt:]
    funcs=[base+v for v in starts]
    # unique sorted
    funcs=sorted(set(funcs))
    pickle.dump(funcs, open(CACHE,'wb'))
    return funcs
def funcs():
    if os.path.exists(CACHE): return pickle.load(open(CACHE,'rb'))
    return build()
def owner(a):
    f=funcs(); i=bisect.bisect_right(f,a)-1
    return f[i] if i>=0 else None
def end(a):
    f=funcs(); i=bisect.bisect_right(f,a)-1
    return f[i+1] if i+1<len(f) else a
