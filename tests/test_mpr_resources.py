"""MPR resource reads require the real profile and preserve unknown Backup results."""
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from a7m5_vm import MPR_RESOURCE_VALUES, mpr_reservations


def test_mpr_resource_width_profile_and_forwarding(tmp_path):
    generated = ROOT / 'runtime/research/bootstrap'
    receipt = json.loads((generated / 'build.json').read_text())
    assert receipt['mpr_memory']['resource_values'] == {str(k): v for k, v in MPR_RESOURCE_VALUES.items()}
    fixture = tmp_path / 'io.c'
    fixture.write_text(r'''
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int __real_open(const char *, int, ...);
ssize_t __real_read(int,void *,size_t);
int __real_close(int);
int __wrap_open(const char *p,int flags,...) {
    if (!strcmp(p,"/sys/firmware/devicetree/base/model")) return 100;
    if (!strcmp(p,"/proc/cmdline")) return 101;
    if (!strcmp(p,"/tmp/a7m5-ui/instance.mac")) return __real_open(getenv("TEST_ID_FILE"),flags);
    return __real_open(p,flags);
}
ssize_t __wrap_read(int fd,void *out,size_t size) {
    if (fd!=100 && fd!=101) return __real_read(fd,out,size);
    const char *p=fd==100 ? (getenv("TEST_BAD_MODEL") ? "wrong" : "A7M5 isolated QEMU bring-up") : getenv("TEST_CMDLINE");
    size_t n=strlen(p)+(fd==100); if (n>size) n=size;
    memcpy(out,p,n); return (ssize_t)n;
}
int __wrap_close(int fd) { return fd==100 || fd==101 ? 0 : __real_close(fd); }
''')
    stub = tmp_path / 'native.c'
    stub.write_text(r'''
#include <errno.h>
#include <stdint.h>
int Backup_nread(uint32_t id,void *out,int bytes) {
    (void)id; (void)out; (void)bytes; errno=EBUSY; return -55;
}
uint64_t Backup_read_8Byte(uint32_t id) { (void)id; return 0xd00d; }
''')
    main = tmp_path / 'check.c'
    main.write_text(r'''
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern int Backup_nread(uint32_t,void *,int);
extern uint64_t Backup_read_8Byte(uint32_t);
int main(void) {
    uint32_t ids[]={IDS};
    int enabled=!strcmp(getenv("A7M5_UI_MPR_RAM"),"1");
    int valid=!strcmp(getenv("TEST_VALID"),"1");
    for (unsigned i=0;i<sizeof(ids)/sizeof(ids[0]);i++) {
        uint64_t value=0xccccccccccccccccULL;
        int rc=Backup_nread(ids[i],&value,8);
        if (valid) { assert(rc==8); printf("%u %llu\n",ids[i],(unsigned long long)value); }
        else { assert(rc==(enabled ? -1 : -55) && value==0xccccccccccccccccULL); }
        value=0xccccccccccccccccULL;
        rc=Backup_nread(ids[i],&value,7);
        assert(rc==(enabled ? -1 : -55) && value==0xccccccccccccccccULL);
    }
    unsigned char mac[8], expected[6]={2,0x77,0x35,0,0,1};
    memset(mac,0xcc,sizeof(mac));
    int identity_on=!strcmp(getenv("A7M5_UI_INSTANCE_IDENTITY"),"1");
    int identity_valid=!strcmp(getenv("TEST_MAC_VALID"),"1");
    int rc=Backup_nread(0xa50000,mac,6);
    if (identity_valid) assert(rc==6 && !memcmp(mac,expected,6) && mac[6]==0xcc && mac[7]==0xcc);
    else { assert(rc==(identity_on ? -1 : -55)); for (unsigned i=0;i<8;i++) assert(mac[i]==0xcc); }
    memset(mac,0xcc,sizeof(mac));
    assert(Backup_nread(0xa50000,mac,5)==(identity_on ? -1 : -55));
    for (unsigned i=0;i<8;i++) assert(mac[i]==0xcc);
    uint64_t untouched=0xababababababababULL;
    errno=EDOM;
    assert(Backup_nread(0x1200,&untouched,8)==-55 && errno==EBUSY && untouched==0xababababababababULL);
    assert(Backup_read_8Byte(0xfa0028)==0x201000000ULL);
    assert(Backup_read_8Byte(0xfa005d)==0x1000000ULL);
}
'''.replace('IDS', ','.join(hex(i) for i in MPR_RESOURCE_VALUES)))
    common = ['cc', '-O2', '-Wall', '-Wextra', '-Werror']
    subprocess.run(common + ['-shared', '-fPIC', str(stub), '-o', str(tmp_path / 'libnative.so')], check=True)
    monitor = tmp_path / 'monitor.so'
    subprocess.run(common + ['-shared', '-fPIC', '-I' + str(generated),
                            str(ROOT / 'source/bootstrap/mwf-memory.c'),
                            str(ROOT / 'source/bootstrap/ui-install.c'), str(ROOT / 'source/ui/sha256.c'),
                            str(fixture), '-Wl,--wrap=open,--wrap=read,--wrap=close', '-ldl', '-o', str(monitor)], check=True)
    executable = tmp_path / 'check'
    subprocess.run(common + [str(main), '-L' + str(tmp_path), '-lnative', '-Wl,-rpath,$ORIGIN',
                            '-o', str(executable)], check=True)
    tokens = mpr_reservations([], 547634688)
    base = {k: v for k, v in os.environ.items() if not k.startswith('TEST_')}
    identity_file = tmp_path / 'identity.mac'
    identity_file.write_bytes(bytes([2, 0x77, 0x35, 0, 0, 1]))
    paths = {'valid': identity_file, 'missing': identity_file, 'model': identity_file, 'disabled': identity_file}
    for mode, data in [('short', bytes(5)), ('long', bytes(7)), ('global', bytes(6)),
                       ('group', bytes([3, 0, 0, 0, 0, 1]))]:
        path = tmp_path / ('identity-' + mode)
        path.write_bytes(data)
        paths[mode] = path
    paths['absent'] = tmp_path / 'absent'
    paths['symlink'] = tmp_path / 'identity-link'
    paths['symlink'].symlink_to(identity_file)
    paths['fifo'] = tmp_path / 'identity-fifo'
    os.mkfifo(paths['fifo'])
    for mode, path in paths.items():
        mpr_valid = mode not in ['missing', 'model', 'disabled']
        env = {**base, 'LD_PRELOAD': str(monitor), 'A7M5_UI_MPR_RAM': '0' if mode == 'disabled' else '1',
               'A7M5_UI_MONITOR_RAM': '1', 'A7M5_UI_TRACE_LOADER': '0',
               'A7M5_UI_INSTANCE_IDENTITY': '0' if mode == 'disabled' else '1',
               'TEST_ID_FILE': str(path), 'TEST_MAC_VALID': '1' if mode in ['valid', 'missing'] else '0',
               'TEST_CMDLINE': ' '.join(tokens[1:] if mode == 'missing' else tokens),
               'TEST_VALID': '1' if mpr_valid else '0'}
        if mode == 'model':
            env['TEST_BAD_MODEL'] = '1'
        result = subprocess.run([str(executable)], env=env, capture_output=True, text=True, check=True, timeout=5)
        if mpr_valid:
            actual = dict(tuple(map(int, line.split())) for line in result.stdout.splitlines())
            assert actual == MPR_RESOURCE_VALUES
