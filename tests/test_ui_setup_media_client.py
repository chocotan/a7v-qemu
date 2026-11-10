"""Host DLL checks for the two-argument, opt-in UI media configuration client."""
import importlib.util
import json
import os
from pathlib import Path
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'source/services/ui-setup'


@pytest.fixture(scope='module')
def media_client_tools(tmp_path_factory):
    tmp = tmp_path_factory.mktemp('setup-media-client')
    contract = json.loads((ROOT / 'runtime/research/ui-media-config-fields/contract.json').read_text())
    support = sorted({int(field['backup_id'], 16) for field in contract['support_config']['fields']} |
                     {int(contract['support_config']['conditional_source']['backup_id'], 16)})
    assert len(support) == 17 and len(contract['slot_record']['bytes']) == 64
    (tmp / 'fixture.h').write_text(r'''
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "monitor.h"
_Static_assert(sizeof(struct m5_setup_request)==72 && M5_SETUP_ABI==1 && M5_SETUP_MEDIA_READ==6,"media ioctl ABI");
struct calls { unsigned opens,closes,ioctls,chunks,multi,read,nread,size,write,chunk_ids[64]; };
extern struct calls calls;
extern void guard_outputs(const void *,size_t);
extern void expect_native(uint32_t *,void **);
extern int Backup_read_multi(uint32_t *,void **);
extern int Backup_read(uint32_t,void *),Backup_nread(uint32_t,void *,int);
extern int Backup_get_datasize(uint32_t),Backup_write(uint32_t,uint32_t,const void *);
static inline unsigned char sample(uint32_t id) { return (unsigned char)(id^(id>>7)^(id>>13)^0x5bU); }
static inline int flag(const char *name) { const char *p=getenv(name);return p && !strcmp(p,"1"); }
static const uint32_t support[]={SUPPORT_IDS};
static inline uint32_t known(unsigned i) { return i<1024 ? A7M5_UI_SETUP_MEDIA_BASE+i:support[i-1024]; }
'''.replace('SUPPORT_IDS', ','.join(f'0x{id:08x}U' for id in support)))
    (tmp / 'fake.c').write_text(r'''
#include "fixture.h"
#include <fcntl.h>
#include <stdarg.h>
#include <sys/syscall.h>
#include <unistd.h>
struct calls calls;
static int device_fd=-1;
static unsigned chunk_calls;
static uint32_t first_id,*native_ids;
static void **native_destinations;
static const unsigned char *guard;
static size_t guarded_bytes;
void guard_outputs(const void *p,size_t n) { guard=p;guarded_bytes=n; }
void expect_native(uint32_t *ids,void **destinations) { native_ids=ids;native_destinations=destinations; }
static void unchanged(void) { for(size_t i=0;i<guarded_bytes;i++)assert(guard[i]==0xa5); }
static int fail(const char *mode) { const char *p=getenv("M5_MEDIA_FAIL");return p && !strcmp(p,mode); }
int open(const char *path,int flags,...) {
    mode_t mode=0;
    if(flags&O_CREAT){va_list ap;va_start(ap,flags);mode=(mode_t)va_arg(ap,int);va_end(ap);}
    if(strcmp(path,M5_SETUP_DEVICE))return (int)syscall(SYS_openat,AT_FDCWD,path,flags,mode);
    assert(device_fd==-1 && flags==(O_RDWR|O_CLOEXEC));unchanged();++calls.opens;
    if(fail("open")){errno=ENOENT;return -1;}
    device_fd=(int)syscall(SYS_openat,AT_FDCWD,"/dev/null",flags,0);assert(device_fd>=0);
    chunk_calls=0;return device_fd;
}
int close(int fd) {
    int rc=(int)syscall(SYS_close,fd);
    if(fd==device_fd){
        unchanged();device_fd=-1;++calls.closes;
        if(fail("close") || fail("second-ioctl-close")){errno=ENOSPC;return -1;}
    }
    return rc;
}
int ioctl(int fd,unsigned long command,...) {
    va_list ap;va_start(ap,command);struct m5_setup_request *r=va_arg(ap,struct m5_setup_request *);va_end(ap);
    assert(fd==device_fd && command==M5_SETUP_IOCTL);unchanged();++calls.ioctls;
    assert(r->version==1 && r->generation==7 && !r->qid && !r->source && !r->reserved);
    const char *module=getenv("M5_MEDIA_MODULE");
    if(!module || strcmp(module,A7M5_UI_SETUP_MEDIA_SIMULATED)){errno=ENOENT;return -1;}
    assert(m5_setup_media_index(r->id)>=0);
    if(r->operation==M5_SETUP_MEDIA_READ){
        assert(r->bytes==32 && r->result==-1 && chunk_calls<2);
        if(!chunk_calls){first_id=r->id;assert((first_id-A7M5_UI_SETUP_MEDIA_BASE)%64==0);}
        assert(r->id==first_id+32*chunk_calls);
        assert(calls.chunks<64);calls.chunk_ids[calls.chunks++]=r->id;
        ++chunk_calls;
        if((chunk_calls==2 && (fail("second-ioctl") || fail("second-ioctl-close"))) ||
           (chunk_calls==1 && fail("first-ioctl"))){errno=EIO;return -1;}
        for(unsigned i=0;i<32;i++)r->data[i]=sample(r->id+i);
        r->result=32;
        const char *failure=getenv("M5_MEDIA_FAIL"),*mutation=NULL;
        if(failure && !strncmp(failure,chunk_calls==1 ? "first-":"second-",chunk_calls==1 ? 6:7))
            mutation=failure+(chunk_calls==1 ? 6:7);
        if(mutation){
            if(!strcmp(mutation,"version"))r->version++;
            if(!strcmp(mutation,"operation"))r->operation++;
            if(!strcmp(mutation,"id"))r->id++;
            if(!strcmp(mutation,"bytes"))r->bytes++;
            if(!strcmp(mutation,"generation"))r->generation++;
            if(!strcmp(mutation,"qid"))r->qid++;
            if(!strcmp(mutation,"source"))r->source++;
            if(!strcmp(mutation,"reserved"))r->reserved++;
            if(!strcmp(mutation,"result"))r->result=31;
            if(!strcmp(mutation,"positive"))return 1;
        }
    }else{
        assert(!chunk_calls);
        assert(r->bytes==(r->operation==M5_SETUP_SIZE ? 0U:1U));
        if(r->operation==M5_SETUP_WRITE){errno=ENOENT;return -1;}
        assert(r->operation==M5_SETUP_READ || r->operation==M5_SETUP_SIZE);
        if(r->operation==M5_SETUP_READ)r->data[0]=sample(r->id);
        r->result=1;
    }
    errno=EINTR;return 0;
}
static int native_result(int result,int error) {
    assert(errno==EDOM);if(!flag("M5_MEDIA_NATIVE_KEEP_ERRNO"))errno=error;
    return flag("M5_MEDIA_NATIVE_KEEP_ERRNO") ? 23:result;
}
int Backup_read_multi(uint32_t *ids,void **destinations) {
    assert(ids==native_ids && destinations==native_destinations);++calls.multi;
    return native_result(-35,EOVERFLOW);
}
int Backup_read(uint32_t id,void *output) { (void)id;(void)output;++calls.read;return native_result(-32,ERANGE); }
int Backup_nread(uint32_t id,void *output,int n) { (void)id;(void)output;(void)n;++calls.nread;return native_result(-31,ENODATA); }
int Backup_get_datasize(uint32_t id) { (void)id;++calls.size;return native_result(-33,ENOTSUP); }
int Backup_write(uint32_t subsystem,uint32_t id,const void *input) {
    assert(subsystem==(id>>16) && input);++calls.write;return native_result(-34,EACCES);
}
''')
    (tmp / 'main.c').write_text(r'''
#include "fixture.h"
#include <unistd.h>
static unsigned char output[64][3];
static uint32_t ids[65];
static void *destinations[64];
static void prepare(uint32_t base) {
    memset(output,0xa5,sizeof(output));guard_outputs(output,sizeof(output));
    for(unsigned i=0;i<64;i++){ids[i]=base+i;destinations[i]=&output[i][1];}
    ids[64]=0;expect_native(ids,destinations);
}
static void no_copy(void) {
    for(unsigned i=0;i<sizeof(output);i++)assert(((unsigned char *)output)[i]==0xa5);
}
static void no_native(void) { assert(!calls.multi && !calls.read && !calls.nread && !calls.size && !calls.write); }
static void forwarded_multi(uint32_t *list,void **out) {
    expect_native(list,out);errno=EDOM;
    assert(Backup_read_multi(list,out)==(flag("M5_MEDIA_NATIVE_KEEP_ERRNO") ? 23:-35));
    assert(errno==(flag("M5_MEDIA_NATIVE_KEEP_ERRNO") ? EDOM:EOVERFLOW));no_copy();
}
static void forwarded_one(uint32_t id) {
    unsigned char v=0xa5;int keep=flag("M5_MEDIA_NATIVE_KEEP_ERRNO");
    errno=EDOM;assert(Backup_read(id,&v)==(keep ? 23:-32) && errno==(keep ? EDOM:ERANGE) && v==0xa5);
    errno=EDOM;assert(Backup_nread(id,&v,1)==(keep ? 23:-31) && errno==(keep ? EDOM:ENODATA) && v==0xa5);
    errno=EDOM;assert(Backup_get_datasize(id)==(keep ? 23:-33) && errno==(keep ? EDOM:ENOTSUP));
    errno=EDOM;assert(Backup_write(id>>16,id,&v)==(keep ? 23:-34) && errno==(keep ? EDOM:EACCES) && v==0xa5);
}
int main(int argc,char **argv) {
    assert(argc>=2);const char *mode=argv[1];
    prepare(A7M5_UI_SETUP_MEDIA_BASE);
    if(!strcmp(mode,"forward")){
        for(unsigned i=0;i<1041;i++)forwarded_one(known(i));
        for(unsigned slot=0;slot<16;slot++){prepare(A7M5_UI_SETUP_MEDIA_BASE+slot*64);forwarded_multi(ids,destinations);}
        forwarded_multi(NULL,(void **)1);ids[0]=A7M5_UI_SETUP_MEDIA_BASE;ids[1]=0;
        forwarded_multi(ids,NULL);assert(!calls.opens && !calls.ioctls && !calls.closes);return 0;
    }
    if(!strcmp(mode,"unknown")){
        const uint32_t unknown[]={0,0x00ceffff,0x00cf0403,0x00cf040f,0x010d006b,0x010d0086,0xffffffff};
        for(unsigned i=0;i<sizeof(unknown)/sizeof(unknown[0]);i++){
            forwarded_one(unknown[i]);ids[0]=unknown[i];ids[1]=A7M5_UI_SETUP_MEDIA_BASE;
            forwarded_multi(ids,(void **)1);
        }
        forwarded_multi(NULL,(void **)1);assert(!calls.opens && !calls.ioctls && !calls.closes);return 0;
    }
    if(!strcmp(mode,"slots") || !strcmp(mode,"budget") || !strcmp(mode,"closed-stderr")){
        if(!strcmp(mode,"closed-stderr"))assert(!close(2));
        unsigned count=!strcmp(mode,"budget") ? 17:16;
        for(unsigned slot=0;slot<count;slot++){
            uint32_t base=A7M5_UI_SETUP_MEDIA_BASE+(slot%16)*64;prepare(base);errno=EDOM;
            assert(Backup_read_multi(ids,destinations)==64 && errno==EDOM);
            for(unsigned i=0;i<64;i++)assert(output[i][0]==0xa5 && output[i][2]==0xa5 && output[i][1]==sample(base+i));
            assert(calls.opens==slot+1 && calls.closes==slot+1 && calls.chunks==2*(slot+1));
            assert(calls.chunk_ids[2*slot]==base && calls.chunk_ids[2*slot+1]==base+32);
        }
        assert(calls.ioctls==2*count);no_native();return 0;
    }
    if(!strcmp(mode,"singles") || !strcmp(mode,"module-disabled") || !strcmp(mode,"missing")){
        guard_outputs(NULL,0);
        int rejected=strcmp(mode,"singles")!=0,expected=!strcmp(mode,"missing") ? ENOSYS:ENOENT;
        for(unsigned i=0;i<1041;i++){
            unsigned char v=0xa5;uint32_t id=known(i);unsigned before=calls.opens;
            errno=EDOM;assert(Backup_get_datasize(id)==(rejected ? -1:1) && errno==(rejected ? expected:EDOM));
            errno=EDOM;assert(Backup_read(id,&v)==(rejected ? -1:1) && errno==(rejected ? expected:EDOM));
            assert(v==(rejected ? 0xa5:sample(id)));v=0xa5;
            errno=EDOM;assert(Backup_nread(id,&v,1)==(rejected ? -1:1) && errno==(rejected ? expected:EDOM));
            assert(v==(rejected ? 0xa5:sample(id)));v=0xa5;
            errno=EDOM;assert(Backup_write(id>>16,id,&v)==-1 && errno==expected && v==0xa5);
            if(!rejected){
                assert(calls.opens==before+4);
                const int bad_counts[]={-1,0,2};
                for(unsigned j=0;j<3;j++)assert(Backup_nread(id,&v,bad_counts[j])==-1 && errno==EINVAL && v==0xa5);
                assert(Backup_read(id,NULL)==-1 && errno==EFAULT && calls.opens==before+4);
            }
        }
        for(unsigned slot=0;rejected && slot<16;slot++){
            prepare(A7M5_UI_SETUP_MEDIA_BASE+slot*64);errno=EDOM;
            assert(Backup_read_multi(ids,destinations)==-1 && errno==expected);no_copy();
        }
        no_native();
        assert(calls.opens==calls.closes && calls.opens==calls.ioctls);
        if(!strcmp(mode,"missing"))assert(!calls.opens);
        return 0;
    }
    if(!strcmp(mode,"invalid")){
        assert(argc==3);const char *bad=argv[2];int expected=EINVAL;
        uint32_t short_ids[2]={A7M5_UI_SETUP_MEDIA_BASE,0};void *short_output[1]={&output[0][1]};
        uint32_t *list=ids;void **out=destinations;
        if(!strcmp(bad,"partial"))ids[32]=0;
        if(!strcmp(bad,"short")){list=short_ids;out=short_output;}
        if(!strcmp(bad,"mixed"))ids[32]=0x1234;
        if(!strcmp(bad,"mixed-slot"))ids[32]+=64;
        if(!strcmp(bad,"reordered")){uint32_t one=ids[1];ids[1]=ids[2];ids[2]=one;}
        if(!strcmp(bad,"unaligned"))ids[0]++;
        if(!strcmp(bad,"last-byte"))ids[0]=A7M5_UI_SETUP_MEDIA_BASE+1023;
        if(!strcmp(bad,"support"))ids[0]=0x00cf0404;
        if(!strcmp(bad,"unterminated"))ids[64]=A7M5_UI_SETUP_MEDIA_BASE+64;
        if(!strcmp(bad,"null-array")){out=NULL;expected=EFAULT;}
        if(!strcmp(bad,"null-first")){out[0]=NULL;expected=EFAULT;}
        if(!strcmp(bad,"null-last")){out[63]=NULL;expected=EFAULT;}
        errno=EDOM;assert(Backup_read_multi(list,out)==-1 && errno==expected);no_copy();no_native();
        assert(!calls.opens && !calls.ioctls && !calls.closes);
        assert(a7m5_setup_monitor_media_multi);
        errno=EDOM;assert(a7m5_setup_monitor_media_multi(NULL,destinations)==-1 && errno==EFAULT);no_copy();return 0;
    }
    assert(!strcmp(mode,"failure") && argc==3);
    errno=EDOM;assert(Backup_read_multi(ids,destinations)==-1 && errno==atoi(argv[2]));no_copy();no_native();
    assert(calls.opens<=1 && calls.closes==(unsigned)(calls.ioctls!=0));
    const char *failure=getenv("M5_MEDIA_FAIL");
    if(failure && !strncmp(failure,"second-",7))assert(calls.ioctls==2);
    else if(failure && !strncmp(failure,"first-",6))assert(calls.ioctls==1);
    else if(failure && !strcmp(failure,"close"))assert(calls.ioctls==2);
    return 0;
}
''')
    common = ['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC), '-I' + str(tmp)]
    subprocess.run(common + ['-shared', '-fPIC', str(tmp / 'fake.c'), '-o', str(tmp / 'fake.so')], check=True)
    monitor_sources = [ROOT / path for path in ['source/bootstrap/mwf-memory.c',
                       'source/bootstrap/input-config.c', 'source/bootstrap/ui-setup.c', 'source/ui/sha256.c']]
    for name, extra in [('monitor.so', [SRC / 'monitor.c']), ('missing.so', [])]:
        subprocess.run(common + ['-shared', '-fPIC', '-I' + str(ROOT / 'runtime/research/input-batch-impl/generated'),
                                *map(str, monitor_sources + extra), '-ldl', '-o', str(tmp / name)], check=True)
    spec = importlib.util.spec_from_file_location('media_client_boot_profile', ROOT / 'source/bootstrap/boot_model_profile.py')
    profile = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(profile)
    profile.write_boot_model_profile(tmp)
    subprocess.run(common + ['-shared', '-fPIC', '-fvisibility=hidden', '-pthread',
                            str(ROOT / 'source/bootstrap/boot-observe.c'), '-ldl', '-o', str(tmp / 'observer.so')], check=True)
    subprocess.run(common + [str(tmp / 'main.c'), '-L' + str(tmp), '-l:fake.so',
                            '-Wl,-rpath,$ORIGIN', '-o', str(tmp / 'check')], check=True)
    symbols = subprocess.check_output(['readelf', '--dyn-syms', '--wide', str(tmp / 'observer.so')], text=True)
    rows = [line.split() for line in symbols.splitlines() if len(line.split()) >= 8]
    assert any(row[4:8] == ['GLOBAL', 'DEFAULT', row[6], 'Backup_read_multi'] and row[6] != 'UND' for row in rows)
    assert any(row[4] == 'WEAK' and row[6:8] == ['UND', 'a7m5_setup_monitor_media_multi'] for row in rows)
    return tmp


def run_client(tmp, mode, *arguments, missing=False, **updates):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('A7M5_UI_', 'M5_MEDIA_'))}
    env.update(LD_PRELOAD=':'.join(str(tmp / name) for name in
                                ['observer.so', 'missing.so' if missing else 'monitor.so', 'fake.so']),
               A7M5_UI_SETUP_PROFILE='ui-setup-functional-v1', A7M5_UI_SETUP_CLOCK='virtual-clock-v1',
               A7M5_UI_SETUP_GENERATION='7', A7M5_UI_SETUP_MEDIA='ui-media-simulated-v1',
               M5_MEDIA_MODULE='ui-media-simulated-v1')
    env.update({key: value for key, value in updates.items() if value is not None})
    for key, value in updates.items():
        if value is None:
            env.pop(key, None)
    result = subprocess.run([str(tmp / 'check'), mode, *map(str, arguments)], env=env,
                            capture_output=True, check=True, timeout=10)
    assert not result.stdout
    return result.stderr.decode().splitlines()


@pytest.mark.parametrize('mode', ['slots', 'budget', 'closed-stderr'])
def test_media_multi_16_slots_32_byte_chunks_and_atomic_output(media_client_tools, mode):
    rows = run_client(media_client_tools, mode)
    assert len(rows) == (0 if mode == 'closed-stderr' else 16)
    for slot, line in enumerate(rows):
        prefix, *fields = line.split()
        row = dict(field.split('=', 1) for field in fields)
        base = 0x00cf0000 + slot * 64
        assert prefix == 'M5_UI_SETUP_MEDIA_MULTI'
        assert row['idbase'] == f'{base:08x}' and row['ids'] == row['bytes'] == row['copied'] == '64'
        assert row['raw64'] == bytes((id ^ (id >> 7) ^ (id >> 13) ^ 0x5b) & 255
                                     for id in range(base, base + 64)).hex()


@pytest.mark.parametrize('profile', [None, '', 'disabled', 'ui-media-simulated-v2'])
def test_media_without_exact_client_opt_in_forwards_every_id(media_client_tools, profile):
    assert run_client(media_client_tools, 'forward', A7M5_UI_SETUP_MEDIA=profile) == []


def test_media_requires_base_profile_and_unknown_first_id_is_transparent(media_client_tools):
    assert run_client(media_client_tools, 'forward', A7M5_UI_SETUP_PROFILE='strict') == []
    assert run_client(media_client_tools, 'unknown') == []
    assert run_client(media_client_tools, 'unknown', M5_MEDIA_NATIVE_KEEP_ERRNO='1') == []
    assert run_client(media_client_tools, 'forward', A7M5_UI_SETUP_MEDIA=None, M5_MEDIA_NATIVE_KEEP_ERRNO='1') == []


def test_media_exact_one_byte_size_read_nread_and_all_writes_refused(media_client_tools):
    assert run_client(media_client_tools, 'singles') == []


@pytest.mark.parametrize('module', [None, 'disabled', 'ui-media-simulated-v2'])
def test_media_module_must_also_opt_in_without_fallback(media_client_tools, module):
    assert run_client(media_client_tools, 'module-disabled', M5_MEDIA_MODULE=module) == []


@pytest.mark.parametrize('case', ['partial', 'short', 'mixed', 'mixed-slot', 'reordered', 'unaligned',
                                  'last-byte', 'support', 'unterminated', 'null-array', 'null-first', 'null-last'])
def test_media_multi_requires_complete_ordered_slot_and_nonnull_outputs(media_client_tools, case):
    assert run_client(media_client_tools, 'invalid', case) == []


@pytest.mark.parametrize('stage', ['first', 'second'])
@pytest.mark.parametrize('mutation', ['version', 'operation', 'id', 'bytes', 'generation', 'qid',
                                      'source', 'reserved', 'result', 'positive', 'ioctl'])
def test_media_multi_rejects_tampered_responses_and_partial_io(media_client_tools, stage, mutation):
    import errno
    expected = errno.EIO if mutation == 'ioctl' else errno.EPROTO
    assert run_client(media_client_tools, 'failure', expected, M5_MEDIA_FAIL=f'{stage}-{mutation}') == []


@pytest.mark.parametrize('failure', ['open', 'close', 'second-ioctl-close'])
def test_media_multi_close_is_required_and_original_error_is_preserved(media_client_tools, failure):
    import errno
    expected = {'open': errno.ENOENT, 'close': errno.ENOSPC, 'second-ioctl-close': errno.EIO}[failure]
    assert run_client(media_client_tools, 'failure', expected, M5_MEDIA_FAIL=failure) == []


@pytest.mark.parametrize('updates', [{'A7M5_UI_SETUP_CLOCK': None}, {'A7M5_UI_SETUP_CLOCK': 'rtc'},
                                    {'A7M5_UI_SETUP_GENERATION': None}, {'A7M5_UI_SETUP_GENERATION': ''},
                                    {'A7M5_UI_SETUP_GENERATION': '0'}, {'A7M5_UI_SETUP_GENERATION': '-1'},
                                    {'A7M5_UI_SETUP_GENERATION': '18446744073709551616'}])
def test_media_multi_requires_existing_clock_and_valid_generation(media_client_tools, updates):
    import errno
    assert run_client(media_client_tools, 'failure', errno.EINVAL, **updates) == []


def test_media_selected_scope_without_weak_client_fails_closed(media_client_tools):
    assert run_client(media_client_tools, 'missing', missing=True) == []
    assert run_client(media_client_tools, 'unknown', missing=True) == []
    assert run_client(media_client_tools, 'forward', missing=True, A7M5_UI_SETUP_MEDIA=None) == []
