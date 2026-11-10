"""The abort interposer must stay inert unless asked and never change the exit status."""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_abort_trace_reports_original_abort_and_assert_callers(tmp_path):
    source = tmp_path / 'probe.c'
    source.write_text(r'''
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv)
{
    errno=EDOM;
    FILE *stream=fopen("/dev/null","r");
    assert(stream && errno==EDOM && fclose(stream)==0);
    if (argc > 1 && !strcmp(argv[1], "assert")) assert(!"m5-abort-trace-probe");
    abort();
}
''')
    trace = tmp_path / 'abort-trace.so'
    common = ['cc', '-O2', '-Wall', '-Wextra', '-Werror']
    subprocess.run(common + ['-shared', '-fPIC', str(ROOT / 'source/bootstrap/abort-trace.c'),
                            '-ldl', '-o', str(trace)], check=True)
    executable = tmp_path / 'probe'
    subprocess.run(common + [str(source), '-o', str(executable)], check=True)

    def run(mode, flag):
        return subprocess.run([str(executable)] + ([mode] if mode else []), timeout=20,
                              env={**os.environ, 'LD_PRELOAD': str(trace),
                                   'A7M5_UI_TRACE_ABORT': flag,
                                   'A7M5_UI_TRACE_PINS': '1'}, 
                              capture_output=True)
    for mode in ['', 'assert']:
        for flag in ['0', 'yes', '']:
            silent = run(mode, flag)
            assert silent.returncode == -6 and b'A7M5_ABORT' not in silent.stderr
            if mode == '':
                assert silent.stderr == b''
    for mode, reason in [('', b'A7M5_ABORT_TRACE reason=abort pid='),
                         ('assert', b'A7M5_ABORT_TRACE reason=assert:main:')]:
        traced = run(mode, '1')
        assert traced.returncode == -6 and reason in traced.stderr
        lines = traced.stderr.decode('ascii', 'replace').splitlines()
        frames = [line for line in lines if line.startswith('A7M5_ABORT_FRAME ')]
        assert len(frames) >= 4
        assert sum('module=?' not in line for line in frames) >= 2
        assert traced.stderr.count(b'A7M5_ABORT_TRACE ') == 1
        ends = [line for line in lines if line.startswith('A7M5_ABORT_END unwind=')]
        assert len(ends) == 1 and int(ends[0].rsplit('=', 1)[1]) >= len(frames)
        if mode == 'assert':
            assert b'Assertion' in traced.stderr       # original path still ran
