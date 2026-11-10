"""Remote-board descriptors are opt-in and occupy a separate reserved subrange."""
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from a7m5_vm import (MP_RESOURCE_ADDR, MP_RESOURCE_BYTES, MP_RESOURCE_SPAN,
                      REMOTE_BOARD_ADDR, REMOTE_BOARD_BYTES)


def test_board_resource_bounds_and_gate(tmp_path):
    assert MP_RESOURCE_ADDR + MP_RESOURCE_BYTES <= REMOTE_BOARD_ADDR
    assert REMOTE_BOARD_ADDR % 4096 == REMOTE_BOARD_BYTES % 4096 == 0
    assert REMOTE_BOARD_BYTES >= 0xffa0 + 0x435c
    assert REMOTE_BOARD_ADDR + REMOTE_BOARD_BYTES <= MP_RESOURCE_ADDR + MP_RESOURCE_SPAN
    stub = tmp_path / 'stub.c'
    stub.write_text(r'''
#include <stdint.h>
uint64_t Backup_read_8Byte(uint32_t id) { return 0xdead00000000ULL | id; }
uint64_t a7m5_bootstrap_board_resource(uint32_t id) {
    return id == 0xfa01a3 ? 0x2f1220000ULL : id == 0xfa01a4 ? 0x20000ULL : 0;
}
''')
    main = tmp_path / 'main.c'
    main.write_text(r'''
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
extern uint64_t Backup_read_8Byte(uint32_t);
int main(void) {
    int enabled = !strcmp(getenv("A7M5_UI_BOARD_RAM"), "1");
    assert(Backup_read_8Byte(0xfa01a3) == (enabled ? 0x2f1220000ULL : 0xdead00fa01a3ULL));
    assert(Backup_read_8Byte(0xfa01a4) == (enabled ? 0x20000ULL : 0xdead00fa01a4ULL));
    assert(Backup_read_8Byte(0xfa01a5) == 0xdead00fa01a5ULL);
}
''')
    common = ['cc', '-O2', '-Wall', '-Wextra', '-Werror']
    subprocess.run(common + ['-shared', '-fPIC', str(stub), '-o', str(tmp_path / 'libstub.so')], check=True)
    monitor = tmp_path / 'monitor.so'
    subprocess.run(common + ['-shared', '-fPIC', str(ROOT / 'source/bootstrap/mwf-memory.c'),
                            str(ROOT / 'source/ui/sha256.c'), '-ldl', '-o', str(monitor)], check=True)
    executable = tmp_path / 'check'
    subprocess.run(common + [str(main), '-L' + str(tmp_path), '-lstub', '-Wl,-rpath,$ORIGIN',
                            '-o', str(executable)], check=True)
    for enabled in ['0', '1', 'true']:
        subprocess.run([str(executable)], env={**os.environ, 'LD_PRELOAD': str(monitor),
                       'A7M5_UI_MONITOR_RAM': '0', 'A7M5_UI_BOARD_RAM': enabled},
                       capture_output=True, check=True, timeout=5)
