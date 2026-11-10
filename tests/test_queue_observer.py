import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_native_dynamic_id_observer_preserves_results(tmp_path):
    stub = tmp_path / 'stub.c'
    stub.write_text(r'''
#include <assert.h>
#include <stdint.h>
#include <errno.h>
int osal_dynamic_id(uint32_t flags, uint32_t subsystem, uint32_t *out) {
    assert(subsystem == 0x55 && errno == EDOM);
    errno = EBUSY;
    if (flags == 0x2a) { assert(out); *out = 0x550123; return 0; }
    if (flags == 0x52) { assert((uintptr_t)out == 0x550123); return 0; }
    return -1024;
}
''')
    main = tmp_path / 'main.c'
    main.write_text(r'''
#include <assert.h>
#include <stdint.h>
#include <errno.h>
extern int osal_dynamic_id(uint32_t,uint32_t,uint32_t *);
int main(void) {
    uint32_t out = 0xcafebabe;
    errno = EDOM; assert(!osal_dynamic_id(0x2a, 0x55, &out) && errno == EBUSY && out == 0x550123);
    errno = EDOM; assert(!osal_dynamic_id(0x52, 0x55, (uint32_t *)(uintptr_t)0x550123) && errno == EBUSY);
    out = 0xcafebabe;
    errno = EDOM; assert(osal_dynamic_id(0x18, 0x55, &out) == -1024 && errno == EBUSY && out == 0xcafebabe);
    return 0;
}
''')
    common = ['cc', '-O2', '-Wall', '-Wextra', '-Werror']
    subprocess.run(common + ['-shared', '-fPIC', str(stub), '-o', str(tmp_path / 'libnative.so')], check=True)
    observer = tmp_path / 'observer.so'
    subprocess.run(common + ['-shared', '-fPIC', str(ROOT / 'source/bootstrap/queue-observe.c'), '-ldl', '-o', str(observer)], check=True)
    check = tmp_path / 'check'
    subprocess.run(common + [str(main), '-L' + str(tmp_path), '-lnative', '-Wl,-rpath,$ORIGIN', '-o', str(check)], check=True)
    result = subprocess.run([str(check)], env={**os.environ, 'LD_PRELOAD': str(observer), 'A7M5_UI_TRACE_IDS': '1'},
                            check=True, capture_output=True, timeout=5)
    assert b'rc=0 id=0x550123' in result.stderr
    assert b'rc=-1024 id=0' in result.stderr
