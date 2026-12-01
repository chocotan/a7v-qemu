import subprocess, re, sys, json
def fdes(path):
    out = subprocess.run(['aarch64-linux-gnu-readelf','--debug-dump=frames',path],
                         capture_output=True, text=True).stdout
    res = []
    for m in re.finditer(r'pc=([0-9a-f]+)\.\.([0-9a-f]+)', out):
        a, b = int(m.group(1),16), int(m.group(2),16)
        if b > a: res.append((a, b, b-a))
    # dedupe / sort
    d = {}
    for a,b,s in res: d.setdefault(a,(a,b,s))
    return [d[k] for k in sorted(d)]
if __name__ == '__main__':
    for p in sys.argv[1:]:
        r = fdes(p)
        print(p, len(r))
        for a,b,s in r[:15]: print(hex(a), hex(b), s)
