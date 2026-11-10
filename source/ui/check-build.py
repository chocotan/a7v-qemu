#!/usr/bin/env python3
"""Record and enforce the original-glibc AArch64 link boundary; no execution."""
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

PROJECT=Path(__file__).resolve().parents[2]
BUILD=PROJECT/'runtime/research/ui-build'
ROOT=PROJECT/'runtime/prepared/root'

def main():
    binary=BUILD/'liba7m5-ui.so'
    raw=binary.read_bytes()
    assert raw[:6]==b'\x7fELF\x02\x01' and struct.unpack_from('<HH',raw,16)==(3,183)
    dynamic=subprocess.check_output(['readelf','-d','-V','-Ws',str(binary)],text=True)
    needed=re.findall(r'\(NEEDED\).*\[(.*?)\]',dynamic)
    assert set(needed)=={'libc.so.6','libdl.so.2','libpthread.so.0','ld-linux-aarch64.so.1'}
    versions=set(re.findall(r'GLIBC_\d+\.\d+',dynamic))
    assert versions=={'GLIBC_2.17'}, versions
    assert '__isoc99_sscanf@GLIBC_2.17' in dynamic and '__fxstat@GLIBC_2.17' in dynamic
    assert '__stack_chk_guard@GLIBC_2.17' in dynamic and '__isoc23_sscanf' not in dynamic
    assert 'BIND_NOW' in dynamic
    source=PROJECT/'source/ui'
    files=[*source.glob('*.c'),*source.glob('*.h'),source/'abi.json',source/'gen-abi.py',source/'Makefile',Path(__file__),
           PROJECT/'source/native/sony-lz77.c',PROJECT/'source/native/sony-lz77.h']
    providers=[ROOT/'lib/aarch64-linux-gnu'/name for name in needed]
    digest=lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    result={'passed':True,'artifact':str(binary.relative_to(PROJECT)),'sha256':digest(binary),'bytes':len(raw),
            'machine':'AArch64','needed':needed,'glibc_versions':sorted(versions),
            'link_inputs':{str(p.relative_to(PROJECT)):digest(p) for p in providers},
            'source_sha256':{str(p.relative_to(PROJECT)):digest(p) for p in files},
            'vm_started':False,'original_ap_pixels_verified':False,'lcd_verified':False}
    (BUILD/'aarch64-build.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({k:result[k] for k in ('passed','artifact','sha256','bytes','glibc_versions','vm_started')},indent=2))
if __name__=='__main__': main()
