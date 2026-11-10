"""BT optional-log absence must fail serialization, never disable native BLE interfaces."""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_bt_log_guard_preserves_native_six_argument_abi(tmp_path):
    stub = tmp_path / 'stub.c'
    stub.write_text(r'''
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
unsigned native_calls;
unsigned native(void *, unsigned char *, size_t, unsigned char, uint16_t, int)
    __asm__("_ZN8BTUtils_6BTBlog13serializeDataEPhmhti");
unsigned native(void *self, unsigned char *buffer, size_t size, unsigned char type, uint16_t code, int value) {
    native_calls++;
    assert(size == 8 && type == 0x34 && code == 0x5678 && value == -59);
    if (!self) return 5;
    assert(self == (void *)0x1234); buffer[0] = 0x71; return 1;
}
''')
    main = tmp_path / 'main.c'
    main.write_text(r'''
#define _GNU_SOURCE
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
extern unsigned native_calls;
unsigned invoke(void *, unsigned char *, size_t, unsigned char, uint16_t, int)
    __asm__("_ZN8BTUtils_6BTBlog13serializeDataEPhmhti");
int main(void) {
    unsigned char bytes[8] = {0};
    setenv("A7M5_UI_BT_LOG_GUARD", "1", 1);
    assert(invoke(0, bytes, 8, 0x34, 0x5678, -59) == 0);
    assert(!native_calls);
    for (unsigned i = 0; i < 8; ++i) assert(!bytes[i]);
    assert(invoke((void *)0x1234, bytes, 8, 0x34, 0x5678, -59) == 1);
    assert(native_calls == 1 && bytes[0] == 0x71);
    setenv("A7M5_UI_BT_LOG_GUARD", "0", 1);
    assert(invoke(0, bytes, 8, 0x34, 0x5678, -59) == 5 && native_calls == 2);
    return 0;
}
''')
    common = ['cc', '-O2', '-Wall', '-Wextra', '-Werror']
    subprocess.run(common + ['-shared', '-fPIC', str(stub), '-o', str(tmp_path / 'libnative.so')], check=True)
    guard = tmp_path / 'guard.so'
    subprocess.run(common + ['-shared', '-fPIC', str(ROOT / 'source/bootstrap/bt-log-guard.c'),
                            '-ldl', '-o', str(guard)], check=True)
    check = tmp_path / 'check'
    subprocess.run(common + [str(main), '-L' + str(tmp_path), '-lnative', '-Wl,-rpath,$ORIGIN',
                            '-o', str(check)], check=True)
    result = subprocess.run([str(check)], env={**os.environ, 'LD_PRELOAD': str(guard)},
                            capture_output=True, check=True, timeout=5)
    assert b'null-object serialize=0; no log published' in result.stderr
