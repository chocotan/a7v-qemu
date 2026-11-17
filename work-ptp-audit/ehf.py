import struct, pickle, os
from elfutil import img
P='fdes.pkl'
def build():
    I=img(); s=I.byname['.eh_frame']; d=s.data()
    pos=0; fdes=[]
    while pos+4 <= len(d):
        ln=struct.unpack_from('<I',d,pos)[0]
        if ln==0: break
        idoff=pos+4
        cid=struct.unpack_from('<I',d,idoff)[0]
        if cid!=0:
            off=struct.unpack_from('<i',d,idoff+4)[0]
            rng=struct.unpack_from('<I',d,idoff+8)[0]
            pc=s['sh_addr']+idoff+4+off
            if rng: fdes.append((pc,rng))
        pos = pos+4+ln
    fdes.sort()
    pickle.dump(fdes,open(P,'wb')); return fdes
def fdes():
    return pickle.load(open(P,'rb')) if os.path.exists(P) else build()
