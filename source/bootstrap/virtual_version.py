#!/usr/bin/env python3
"""Explicit virtual-instance compatibility metadata, never inferred Sony installed version."""
import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[2]
APP_SHA='23ab675f1551f19d17cbe54dff0cbf28ffeaef7e765585f4093d36cdada33472'
VERSION_DSO_SHA='3f8315d3b44b3b02e2fd78922bda619177f37c5a5c0bcf85d3f8522d869ca161'
KIND='virtual-current-firmware-version-v1'


def encode_version(text):
    match=re.fullmatch(r'(0|[1-9][0-9]?)\.([0-9]{2})',text)
    if not match:
        raise ValueError('explicit version requires decimal major 0..99 and two-digit minor')
    major,minor=map(int,match.groups())
    bcd=lambda n: (n//10)*16+n%10
    return bytes([bcd(minor),bcd(major)])


def generate(version,output,app,version_dso):
    for path,expected in [(app,APP_SHA),(version_dso,VERSION_DSO_SHA)]:
        if hashlib.sha256(path.read_bytes()).hexdigest()!=expected:
            raise ValueError('original version contract asset changed: '+str(path))
    payload=encode_version(version)
    output.mkdir(parents=True,exist_ok=True)
    target=output/'dat4'
    target.write_bytes(payload)
    if target.read_bytes()!=payload:
        raise RuntimeError('virtual version file readback failed')
    record={'kind':KIND,'compatibility_version':version,'bytes':2,
            'sha256':hashlib.sha256(payload).hexdigest(),'encoding':'minorBCD,majorBCD',
            'source':'explicit local virtual-instance compatibility configuration',
            'original_installed_product_version_verified':False,'Sony_factory_value':False,
            'app_sha256':APP_SHA,'version_reader_sha256':VERSION_DSO_SHA,
            'guest_path':'/setting/updater/dat4','must_install_before_original_GetVersion_init':True,
            'vm_started':False,'original_reader_consumed':False}
    (output/'version.json').write_text(json.dumps(record,indent=2)+'\n')
    return record


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compat-version',required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    result=generate(args.compat_version,args.output,ROOT/'runtime/prepared/root/usr/lib/appFw.so',
                    ROOT/'runtime/prepared/root/usr/lib/libInfraGetVersion.so')
    print('VIRTUAL_VERSION_RESOURCE_PASS',result['compatibility_version'],result['sha256'])


if __name__=='__main__':
    main()
