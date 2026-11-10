#!/usr/bin/env python3
"""Build the guest stream2 content check against the supplied original glibc."""
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools'))
from a7m5_assets import PREPARED, digest, verify_prepared
from a7m5_vm import MPR_BACKING_RANGES, MPR_LOGICAL_WINDOW


def main():
    verify_prepared()
    out = ROOT / 'runtime/research/stream2-selfcheck-build'
    out.mkdir(parents=True, exist_ok=True)
    domains = [(begin if i < 2 else MPR_LOGICAL_WINDOW[0], begin, end - begin)
               for i, (begin, end) in enumerate(MPR_BACKING_RANGES)]
    header = out / 'stream2-profile-generated.h'
    header.write_text('/* Generated from the same typed backing as this guest. */\n'
                      'static const uint64_t stream2_domains[3][3] = {\n' +
                      ''.join('    {%#xULL,%#xULL,%#xULL},\n' % row for row in domains) + '};\n')
    source = ROOT / 'source/services/stream2/selfcheck.c'
    libc = PREPARED / 'root/lib/aarch64-linux-gnu'
    libraries = [libc / p for p in ['libc-2.31.so', 'ld-2.31.so']]
    artifact = out / 'a7m5-stream2-selfcheck'
    command = ['clang', '--target=aarch64-linux-gnu', '-std=c11', '-fuse-ld=lld', '-nostdlib',
               '-O2', '-mno-outline-atomics', '-Wall', '-Wextra', '-Werror', '-fPIE', '-pie',
               '-isystem', '/usr/aarch64-linux-gnu/include', '-I' + str(out),
               '-Wl,-e,_start', '-Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1',
               str(source), *map(str, libraries), '-o', str(artifact)]
    subprocess.run(command, check=True)
    versions = subprocess.run(['readelf', '--version-info', str(artifact)], capture_output=True,
                              text=True, check=True).stdout
    used = sorted(set(re.findall(r'GLIBC_[0-9.]+', versions)))
    if used != ['GLIBC_2.17']:
        raise ValueError('native stream2 check needs a different glibc: ' + repr(used))
    receipt = {'command': command, 'artifact': {'path': str(artifact.relative_to(ROOT)),
               'sha256': digest(artifact), 'bytes': artifact.stat().st_size},
               'source_sha256': digest(source), 'profile_sha256': digest(header), 'domains': domains,
               'glibc_inputs': {p.name: digest(p) for p in libraries}, 'versions': used,
               'guest_executed': False, 'native_mmap_verified': False, 'original_mpr_consumed': False}
    (out / 'build.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(json.dumps(receipt['artifact'], indent=2))


if __name__ == '__main__':
    main()
