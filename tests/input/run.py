#!/usr/bin/env python3
"""Host-only native API mocks; all products/logs stay in input-build."""
import json
import os
import subprocess
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'runtime/research/input-build'
SRC = ROOT / 'source/input'
TESTS = ROOT / 'tests/input'


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    commands = []
    def run(command, **kwargs):
        result = subprocess.run([str(x) for x in command], text=True, capture_output=True, **kwargs)
        commands.append({'command': [str(x) for x in command], 'rc': result.returncode,
                         'stdout': result.stdout, 'stderr': result.stderr})
        (OUT / 'host-tests.json').write_text(json.dumps({'passed': False, 'commands': commands}, indent=2)+'\n')
        result.check_returncode()
        return result
    common = ['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-I'+str(SRC)]
    run(common + [TESTS/'test_sender.c', SRC/'sender.c', '-o', OUT/'test-sender'])
    sender = run([OUT/'test-sender'])
    run(common + ['-shared','-fPIC',TESTS/'mock_receive.c','-Wl,-soname,libm5-input-mock.so',
                  '-o',OUT/'libm5-input-mock.so'])
    run(common + ['-shared','-fPIC','-fvisibility=hidden',SRC/'observe.c','-ldl',
                  '-o',OUT/'libm5-key-observe-host.so'])
    run(common + [TESTS/'test_observer.c','-L'+str(OUT),'-Wl,-rpath,'+str(OUT),
                  '-l:libm5-input-mock.so','-o',OUT/'test-observer'])
    env = {**os.environ, 'LD_PRELOAD': str(OUT/'libm5-key-observe-host.so')}
    observer = run([OUT/'test-observer'],env=env)
    lines = observer.stderr.splitlines()
    assert len(lines)==64 and all(x.startswith('M5_KEY_RECV ') for x in lines)
    expected = bytes.fromhex('ab0100000000000001000000' + '00'*20).hex()
    assert all(x.endswith('raw='+expected) for x in lines)
    (OUT/'observer-host.log').write_text(observer.stderr)
    bound = run([OUT/'test-observer'], env={**env, 'A7M5_UI_VIRTUAL_INPUT': '1'})
    bound_lines = bound.stderr.splitlines()
    bind_rows = [x for x in bound_lines if x.startswith('M5_VINPUT_READER_BIND ')]
    recv_rows = [x for x in bound_lines if x.startswith('M5_KEY_RECV ')]
    assert len(bind_rows)==1 and 'rc=-2' in bind_rows[0] and 'original_receive_unaffected=1' in bind_rows[0]
    normalize=lambda rows:[re.sub(r'pid=[0-9]+','pid=<pid>',x) for x in rows]
    assert normalize(recv_rows)==normalize(lines)
    (OUT/'observer-bind-failure-host.log').write_text(bound.stderr)
    (OUT/'host-tests.json').write_text(json.dumps({'passed': True, 'commands': commands,
        'packet_cases':12, 'observer_log_records':len(lines), 'reader_bind_failure_preserved_native':True, 'vm_started':False,
        'original_ap_consumed':False},indent=2)+'\n')
    print(sender.stdout.strip())
    print(observer.stdout.strip())


if __name__ == '__main__':
    main()
