"""Passive sender observation must preserve caller data, errno and native results."""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_ipc_observer_preserves_native_calls(tmp_path):
    stub = tmp_path / 'stub.c'
    stub.write_text(r'''
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
static unsigned calls;
unsigned observed_calls(void) { return calls; }
uint64_t a7m5_bootstrap_cache_resource(unsigned id) {
    assert(id==0xfa0191||id==0xfa0192);
    return getenv("TEST_CACHE_BACKING") ? (id==0xfa0191?UINT64_C(0x2e0000000):UINT64_C(0x1000000)):0;
}
uint64_t Backup_read_8Byte(unsigned id) {
    assert(errno==EDOM);++calls;errno=EIO;return UINT64_C(0xfefd000000000000)+id;
}
int osal_snd_sync_msg(unsigned id, void *data) {
    assert(id == 0x1234 && data && errno == EDOM); ++calls;
    errno = EBUSY; return -71;
}
int Backup_nread(unsigned id, void *data, int bytes) {
    assert(errno == EDOM); ++calls;
    if (id == 0x1201) { assert(data == (void *)1 && bytes == -1); errno = EBADF; return -1020; }
    assert(id == 0x1200 && data && bytes == 3);
    errno = ENODATA; return 3;
}
int osal_snd_msg(unsigned id, void *data) {
    assert(id == 0x90000001u && data == (void *)1 && errno == EAGAIN); ++calls;
    errno = ENOSPC; return -72;
}
int Backup_get_datasize(unsigned id) {
    assert((id == 0x7a0001 || id == 0x1234) && errno == EDOM); ++calls;
    errno = ENODATA; return -17;
}
int Backup_read(unsigned id, void *data) {
    assert((id == 0x7a0001 || id == 0x1234) && data && errno == EDOM); ++calls;
    ((unsigned char *)data)[0] = 0x3c;
    errno = EIO; return -18;
}
''')
    main = tmp_path / 'main.c'
    main.write_text(r'''
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
extern uint64_t Backup_read_8Byte(unsigned);
extern unsigned observed_calls(void);
extern int osal_snd_sync_msg(unsigned, void *), osal_snd_msg(unsigned, void *);
extern int Backup_nread(unsigned, void *, int);
extern int Backup_get_datasize(unsigned), Backup_read(unsigned, void *);
int main(int argc, char **argv) {
    unsigned char data[512], before[512];
    if (argc==2 && !strcmp(argv[1],"cache-resources")) {
        const char *profile=getenv("A7M5_UI_CACHE_RAM");
        int selected=profile&&!strcmp(profile,"virtual-ui-cache16-v1");
        for (unsigned id=0xfa0191;id<=0xfa0193;++id) {
            errno=EDOM;uint64_t value=Backup_read_8Byte(id);
            if (selected&&id!=0xfa0193) {
                uint64_t expected=getenv("TEST_CACHE_BACKING") ?
                    (id==0xfa0191?UINT64_C(0x2e0000000):UINT64_C(0x1000000)):0;
                assert(value==expected&&errno==EDOM);
            } else assert(value==UINT64_C(0xfefd000000000000)+id&&errno==EIO);
        }
        assert(observed_calls()==(selected?1:3));return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "backup-budget")) {
        for (unsigned i = 0; i < 270; ++i) {
            errno = EDOM; assert(Backup_nread(0x1200, data, 3) == 3 && errno == ENODATA);
        }
        assert(observed_calls() == 270); return 0;
    }
    if (argc == 3) {
        assert(!strcmp(argv[1], "input-config") && getenv("A7M5_UI_INPUT_CONFIG"));
        unsigned char first[416], second[416];
        memset(first, 0xa5, sizeof first); memset(second, 0x5a, sizeof second);
        assert(Backup_get_datasize(0x7a0001) == 416);
        assert(Backup_read(0x7a0001, first) == 416);
        assert(Backup_get_datasize(0x7a0001) == 416);
        assert(Backup_read(0x7a0001, second) == 416);
        assert(!memcmp(first, second, sizeof first) && observed_calls() == 0);
        FILE *out = fopen(argv[2], "wb"); assert(out);
        assert(fwrite(first, 1, sizeof first, out) == sizeof first && !fclose(out));
        errno = EDOM; assert(Backup_get_datasize(0x1234) == -17 && errno == ENODATA);
        errno = EDOM; assert(Backup_read(0x1234, data) == -18 && errno == EIO);
        assert(observed_calls() == 2);
        return 0;
    }
    assert(argc == 1);
    for (unsigned i = 0; i < sizeof data; ++i) data[i] = (unsigned char)(i * 3 + 1);
    memcpy(before, data, sizeof data);
    errno = EDOM;
    assert(osal_snd_sync_msg(0x1234, data) == -71 && errno == EBUSY);
    assert(memcmp(before, data, sizeof data) == 0);
    errno = EAGAIN;
    assert(osal_snd_msg(0x90000001u, (void *)1) == -72 && errno == ENOSPC);
    errno = EDOM;
    assert(Backup_nread(0x1200, data, 3) == 3 && errno == ENODATA);
    assert(memcmp(before, data, sizeof data) == 0);
    assert(observed_calls() == 3);
    errno = EDOM;
    assert(Backup_nread(0x1201, (void *)1, -1) == -1020 && errno == EBADF);
    for (unsigned i = 0; i < 2; ++i) {
        unsigned id = i ? 0x1234 : 0x7a0001;
        errno = EDOM;
        assert(Backup_get_datasize(id) == -17 && errno == ENODATA);
        errno = EDOM;
        assert(Backup_read(id, data) == -18 && errno == EIO && data[0] == 0x3c);
    }
    assert(observed_calls() == 8);
    return 0;
}
''')
    observer = tmp_path / 'observe.so'
    common = ['cc', '-O2', '-Wall', '-Wextra', '-Werror']
    subprocess.run(common + ['-shared', '-fPIC', str(stub), '-o', str(tmp_path / 'libstub.so')], check=True)
    subprocess.run(common + ['-shared', '-fPIC', str(ROOT / 'source/bootstrap/ipc-observe.c'),
                            '-ldl', '-o', str(observer)], check=True)
    monitor = tmp_path / 'monitor.so'
    generated = ROOT / 'runtime/research/input-batch-impl/generated/virtual_input_config_generated.h'
    if not generated.is_file():
        subprocess.run(['python3', '-B', str(ROOT / 'source/services/virtual-input/build.py'),
                        '--status-qid', '0x807a0060'], check=True)
    subprocess.run(common + ['-shared', '-fPIC', '-I' + str(generated.parent),
                            str(ROOT / 'source/bootstrap/mwf-memory.c'),
                            str(ROOT / 'source/bootstrap/input-config.c'),
                            str(ROOT / 'source/ui/sha256.c'), '-ldl', '-o', str(monitor)], check=True)
    executable = tmp_path / 'check'
    subprocess.run(common + [str(main), '-L' + str(tmp_path), '-lstub', '-Wl,-rpath,$ORIGIN',
                            '-o', str(executable)], check=True)
    for preload in [str(observer), str(monitor) + ':' + str(observer)]:
        for enabled in ['0', '1']:
            result = subprocess.run([str(executable)], env={**os.environ, 'LD_PRELOAD': preload,
                                    'A7M5_UI_TRACE_IPC': enabled, 'A7M5_UI_TRACE_LOADER': '1',
                                    'A7M5_UI_TRACE_INPUT_CONFIG': enabled,
                                    'A7M5_UI_TRACE_BACKUP': enabled},
                                    capture_output=True, check=True, timeout=5)
            if enabled == '1':
                assert b'SYNC_ENTER' in result.stderr and b'rc=-71' in result.stderr
                assert b'observed=32 raw=' in result.stderr
                assert b'id=90000001' in result.stderr and b'observed=0 raw=' in result.stderr
                if str(monitor) in preload:
                    assert result.stderr.count(b'M5_INPUT_CONFIG ') == 2
                    assert b'SIZE ' in result.stderr and b'rc=-17' in result.stderr
                    assert b'READ ' in result.stderr and b'rc=-18' in result.stderr
                    assert b'observed=0 caller=' in result.stderr
                    lines = [line for line in result.stderr.splitlines() if line.startswith(b'M5_BACKUP_API ')]
                    assert len(lines) == 6
                    assert b'NREAD ' in lines[0] and b'id=00001200 bytes=3 rc=3' in lines[0]
                    assert b'id=00001201 bytes=-1 rc=-1020' in lines[1]
                    assert all(b'observed=0 provider=native' in line for line in lines)
                    assert b'SIZE ' in lines[2] and b'bytes=0 rc=-17' in lines[2]
                    assert b'READ ' in lines[3] and b'bytes=-1 rc=-18' in lines[3]
            else:
                assert result.stderr == b''
    for flag, count in [('0', 0), ('true', 0), ('1', 256)]:
        budget = subprocess.run([str(executable), 'backup-budget'],
            env={**os.environ, 'LD_PRELOAD': str(monitor), 'A7M5_UI_TRACE_BACKUP': flag,
                 'A7M5_UI_TRACE_INPUT_CONFIG': '0'}, capture_output=True, check=True, timeout=5)
        lines = budget.stderr.splitlines()
        assert len(lines) == count
        if count:
            assert b'n=255 ' in lines[-1]
    for cache in ['', '1', 'virtual-ui-cache16-v1-extra', 'virtual-ui-cache16-v1']:
        for backing in ({},{'TEST_CACHE_BACKING':'1'}):
            subprocess.run([str(executable),'cache-resources'],
                env={**os.environ,'LD_PRELOAD':str(monitor),'A7M5_UI_CACHE_RAM':cache,**backing},
                capture_output=True,check=True,timeout=5)
    configured = tmp_path / 'configured.bin'
    subprocess.run([str(executable), 'input-config', str(configured)],
                   env={**os.environ, 'LD_PRELOAD': str(monitor) + ':' + str(observer),
                        'A7M5_UI_INPUT_CONFIG': 'virtual-six-tact-resident-v1',
                        'A7M5_UI_TRACE_INPUT_CONFIG': '0'}, check=True, timeout=5)
    assert configured.read_bytes() == (ROOT / 'runtime/research/input-batch-impl/input-config.bin').read_bytes()