"""The OSAL send observer must forward unchanged and only print watched csids."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_msg_observer_forwards_native_results_and_is_bounded(tmp_path):
    stub = tmp_path / 'stub.c'
    stub.write_text(r'''
#include <stdint.h>
int stubbed_snd(uint32_t id) { return id == 0x92840747u ? -1020 : -3; }
int osal_snd_msg(uint32_t id, void *body) { (void)body; return stubbed_snd(id); }
int osal_snd_sync_msg(uint32_t id, void *body) { (void)body; return id == 0x809243d8u ? -1020 : 0; }
unsigned osal_msg_size(void *body) { (void)body; return 10; }
uint32_t osal_get_msg_src(void *body) { (void)body; return 0x81cfu; }
''')
    main = tmp_path / 'main.c'
    main.write_text(r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
static char payload[72];
int osal_snd_msg(uint32_t, void *), osal_snd_sync_msg(uint32_t, void *);
int main(void) {
    assert(osal_snd_msg(0x92840747u, payload) == -1020);
    assert(osal_snd_msg(0x12345678u, payload) == -3);
    assert(osal_snd_sync_msg(0x809243d8u, payload) == -1020);
    for (unsigned i = 0; i < 40; ++i) assert(osal_snd_msg(0x92840747u, payload) == -1020);
    return 0;
}
''')
    observer = tmp_path / 'observe.so'
    common = ['cc', '-O2', '-Wall', '-Wextra', '-Werror']
    subprocess.run(common + ['-shared', '-fPIC', str(stub), '-o', str(tmp_path / 'libstub.so')], check=True)
    subprocess.run(common + ['-shared', '-fPIC', str(ROOT / 'source/bootstrap/msg-observe.c'),
                            '-ldl', '-o', str(observer)], check=True)
    executable = tmp_path / 'probe'
    subprocess.run(common + [str(main), '-L' + str(tmp_path), '-lstub', '-Wl,-rpath,$ORIGIN',
                            '-o', str(executable)], check=True)

    def run(flag):
        return subprocess.run([str(executable)], timeout=20, check=True, capture_output=True,
                              env={'PATH': '/usr/bin:/bin', 'LD_PRELOAD': str(observer),
                                   'A7M5_UI_TRACE_MSG': flag})
    assert run('0').stderr == b'' and run('').stderr == b''
    traced = run('1').stderr.decode('ascii').splitlines()
    assert [line.split()[1:4] for line in traced] == \
        [['op=snd', 'qid=0x92840747', 'bytes=10']] + [['op=sync', 'qid=0x809243d8', 'bytes=10']] + \
        [['op=snd', 'qid=0x92840747', 'bytes=10']] * 31
    assert all('src=0x81cf rc=-1020 caller=' in line for line in traced)
