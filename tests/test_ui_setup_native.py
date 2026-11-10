"""Native UI setup gates. Host processes and cross-compilation only, never a VM."""
import importlib.util
import json
import os
from pathlib import Path
import subprocess

import pytest

ROOT=Path(__file__).resolve().parents[1]
SRC=ROOT/'source/services/ui-setup'
OUT=ROOT/'runtime/research/ui-setup-native-impl'


def load_builder():
    spec=importlib.util.spec_from_file_location('setup_native_build',SRC/'build.py')
    builder=importlib.util.module_from_spec(spec);spec.loader.exec_module(builder)
    return builder


def generated_assets(tmp):
    builder=load_builder()
    builder.write_assets_header(tmp/'assets_generated.h',builder.original_contract(tmp),builder.locale_assets())
    return tmp


def test_native_adapter_o2_and_sanitizers(tmp_path):
    for name,flags in [('O2',['-O2','-pedantic']),('asan-ubsan',['-O2','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
        binary=tmp_path/name
        subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Wconversion','-Wshadow',*flags,
                        str(SRC/'native.c'),str(ROOT/'source/bootstrap/ui-setup.c'),str(SRC/'selfcheck.c'),'-o',str(binary)],check=True)
        result=subprocess.run([binary],text=True,capture_output=True,check=True,timeout=10)
        assert 'UI_SETUP_NATIVE_HOST_PASS' in result.stdout and 'real_monotonic=1 rollback=1' in result.stdout


def test_device_lifecycle_init_failures_and_copyout_rollback(tmp_path):
    generated=generated_assets(tmp_path)
    for name,flags in [('O2',['-O2']),('asan-ubsan',['-O2','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie'])]:
        binary=tmp_path/('device-'+name)
        subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-Wno-unused-parameter',
                        '-Wno-sign-compare','-pthread',*flags,'-I'+str(generated),
                        str(SRC/'device_selfcheck.c'),str(SRC/'native.c'),
                        str(ROOT/'source/bootstrap/ui-setup.c'),'-o',str(binary)],check=True)
        result=subprocess.run([binary],text=True,capture_output=True,check=True,timeout=10)
        assert 'UI_SETUP_DEVICE_HOST_PASS' in result.stdout and 'copyout_rollback=1 no_zero_ack=1' in result.stdout


def test_pinned_original_contract_and_reject_changed_content(tmp_path):
    builder=load_builder()
    fixed=builder.original_contract(tmp_path)
    contract=json.loads((tmp_path/'original-contract.json').read_text())
    assert len(contract['windows'])>=20 and len(fixed)==9
    assert 'copied byte count' in contract['Backup_write_ABI']
    assert contract['direct_ioctl']['request_u32']==0x80000006
    assert contract['direct_ioctl']['masked_index']==6 and contract['direct_ioctl']['handler_text_offset']==0x27c8
    builder.ASSETS=dict(builder.ASSETS)
    key=next(iter(builder.ASSETS));guest,_=builder.ASSETS[key]
    builder.ASSETS[key]=(guest,'0'*64)
    with pytest.raises(ValueError,match='original content'):builder.original_contract(tmp_path)


@pytest.fixture(scope='module')
def monitor_tools(tmp_path_factory):
    tmp=tmp_path_factory.mktemp('setup-monitor')
    stub=tmp/'stub.c'
    stub.write_text(r'''
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "abi.h"
static int device_fd=-1,armed,called;
static unsigned reads_after_write;
static int fail(const char *s) { const char *p=getenv("M5_TEST_FAIL");return p && !strcmp(p,s); }
int open(const char *p,int flags,...) {
    mode_t mode=0;if(flags&O_CREAT){va_list ap;va_start(ap,flags);mode=(mode_t)va_arg(ap,int);va_end(ap);}
    if(strcmp(p,M5_SETUP_DEVICE))return (int)syscall(SYS_openat,AT_FDCWD,p,flags,mode);
    if(fail("open")){errno=ENOENT;return -1;}
    assert(flags==(O_RDWR|O_CLOEXEC));
    device_fd=(int)syscall(SYS_openat,AT_FDCWD,getenv("M5_TEST_STATE"),flags,0);
    reads_after_write=0;return device_fd;
}
int close(int fd) {
    int rc=(int)syscall(SYS_close,fd);
    if(fd==device_fd){device_fd=-1;armed=0;if(fail("close")){errno=ENOSPC;return -1;}}
    return rc;
}
int ioctl(int fd,unsigned long cmd,...) {
    va_list ap;struct m5_setup_request *r;unsigned char values[41];int i=-1,locale;
    va_start(ap,cmd);r=va_arg(ap,struct m5_setup_request *);va_end(ap);
    assert(fd==device_fd && cmd==M5_SETUP_IOCTL && r->generation==7 && r->version==1);
    if(fail("ioctl")){errno=EIO;return -1;}
    if(r->operation==M5_SETUP_CLOCK_BEGIN){assert(r->qid==0x90013d && r->bytes==32 && !r->source);armed=1;called=0;r->result=0;if(fail("identity"))r->generation++;return 0;}
    if(r->operation==M5_SETUP_CLOCK_END){assert(armed);armed=0;if(!called && !r->result){errno=EPROTO;return -1;}return 0;}
    assert(!flock(fd,LOCK_EX));assert(pread(fd,values,sizeof(values),0)==(ssize_t)sizeof(values));
    if(r->id==A7M5_UI_SETUP_REQUEST)i=0;if(r->id==A7M5_UI_SETUP_MIRROR)i=1;if(r->id==A7M5_UI_SETUP_GUIDE)i=2;
    locale=m5_setup_locale_index(r->id);
    if(locale>=0) {
        pid_t owner=0;
        const char *profile=getenv("M5_TEST_MODULE_LOCALE");
        if(!profile || strcmp(profile,A7M5_UI_SETUP_LOCALE_ENGLISH)){flock(fd,LOCK_UN);errno=ENOENT;return -1;}
        assert(pread(fd,&owner,sizeof(owner),41)==sizeof(owner));
        if(owner && owner!=getpid()){flock(fd,LOCK_UN);errno=EPERM;return -1;}
        if(!owner){owner=getpid();assert(pwrite(fd,&owner,sizeof(owner),41)==sizeof(owner));}
        i=3+locale;
    }
    assert(i>=0);
    if(r->operation==M5_SETUP_WRITE){
        if(locale>=0 && r->id!=A7M5_UI_SETUP_LANGUAGE){flock(fd,LOCK_UN);errno=ENOENT;return -1;}
        if(locale>=0 ? r->data[0]!=0:r->data[0]>1){flock(fd,LOCK_UN);errno=EINVAL;return -1;}
        values[i]=r->data[0];assert(pwrite(fd,values,sizeof(values),0)==(ssize_t)sizeof(values));reads_after_write=1;
    } else if(r->operation==M5_SETUP_READ){
        r->data[0]=values[i];if(reads_after_write && fail("readback"))r->data[0]^=1;
    } else assert(r->operation==M5_SETUP_SIZE);
    assert(!flock(fd,LOCK_UN));r->result=fail("result") ? 0:1;
    if(fail("identity"))r->generation++;
    return 0;
}
int Backup_nread(unsigned id,void *p,int n){(void)id;(void)p;(void)n;assert(errno==EDOM);errno=ENODATA;return -31;}
int Backup_read(unsigned id,void *p){(void)id;(void)p;assert(errno==EDOM);errno=ERANGE;return -32;}
int Backup_get_datasize(unsigned id){(void)id;assert(errno==EDOM);errno=ENOTSUP;return -33;}
int Backup_write(unsigned sub,unsigned id,const void *p){assert(((sub==0xabcd && id==0x1234) || (m5_setup_locale_index(id)>=0 && sub==(id>>16))) && p && errno==EDOM);errno=EACCES;return -34;}
int osal_snd_sync_direct(unsigned qid,void *p){
    unsigned char *b=p;
    assert(errno==EDOM);
    if(qid!=0x90013d){assert(qid==0x90013e);errno=ENOBUFS;return -77;}
    assert(armed);
    if(fail("native")){errno=EBUSY;return -1020;}
    if(fail("unconsumed"))return 0;
    called=1;b[18]=0;b[19]=b[16]==2 ? 0:0xfc;
    if(b[16]==2){b[20]=0xea;b[21]=7;b[22]=11;b[23]=7;}
    errno=ENODATA;return 0;
}
''')
    main=tmp/'main.c'
    main.write_text(r'''
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "abi.h"
extern int Backup_nread(unsigned,void *,int),Backup_read(unsigned,void *),Backup_get_datasize(unsigned),Backup_write(unsigned,unsigned,const void *);
extern int osal_snd_sync_direct(unsigned,void *);
static void forwards(void) {
    unsigned char v=3;
    errno=EDOM;assert(Backup_nread(0x1234,&v,2)==-31 && errno==ENODATA);
    errno=EDOM;assert(Backup_read(0x1234,&v)==-32 && errno==ERANGE);
    errno=EDOM;assert(Backup_get_datasize(0x1234)==-33 && errno==ENOTSUP);
    errno=EDOM;assert(Backup_write(0xabcd,0x1234,&v)==-34 && errno==EACCES);
    errno=EDOM;assert(osal_snd_sync_direct(0x90013e,&v)==-77 && errno==ENOBUFS);
}
int main(int argc,char **argv){
    unsigned char v=0xa5,wire[48]={48};int rc,status;pid_t child;
    assert(argc==2);forwards();
    if(!strncmp(argv[1],"locale",6)) {
        unsigned i;
        for(i=0;i<38;i++) {
            unsigned id=i<35 ? 0x010d008fU+i : i==35 ? 0x010d0189U : i==36 ? 0x02cf03ffU : 0x010d00bfU;
            unsigned char expected=i==0 || i==37 ? 1:i==36 ? 0:2;
            v=0xa5;
            if(!strcmp(argv[1],"locale-forward")) {
                errno=EDOM;assert(Backup_read(id,&v)==-32 && errno==ERANGE && v==0xa5);
                errno=EDOM;assert(Backup_nread(id,&v,1)==-31 && errno==ENODATA && v==0xa5);
                errno=EDOM;assert(Backup_get_datasize(id)==-33 && errno==ENOTSUP);
                errno=EDOM;assert(Backup_write(id>>16,id,&v)==-34 && errno==EACCES && v==0xa5);
                continue;
            }
            if(!strcmp(argv[1],"locale-module-disabled")) {
                errno=EDOM;assert(Backup_read(id,&v)==-1 && errno==ENOENT && v==0xa5);
                assert(Backup_get_datasize(id)==-1 && errno==ENOENT);
                assert(Backup_nread(id,&v,1)==-1 && v==0xa5);
                assert(Backup_write(id>>16,id,&v)==-1 && v==0xa5);
                continue;
            }
            errno=EDOM;assert(Backup_get_datasize(id)==1 && errno==EDOM);
            assert(Backup_read(id,&v)==1 && v==expected);
            v=255;assert(Backup_nread(id,&v,1)==1 && v==expected);
            v=0xa5;assert(Backup_nread(id,&v,2)==-1 && errno==EINVAL && v==0xa5);
            assert(Backup_nread(id,&v,0)==-1 && v==0xa5);
            v=expected;
            if(i==36) {
                assert(Backup_write(id>>16,id,&v)==1);
                v=1;assert(Backup_write(id>>16,id,&v)==-1 && errno==EINVAL);
                v=255;assert(Backup_read(id,&v)==1 && v==0);
            } else assert(Backup_write(id>>16,id,&v)==-1 && errno==ENOENT);
        }
        if(!strcmp(argv[1],"locale")) {
            child=fork();assert(child>=0);
            if(!child){v=255;assert(Backup_read(A7M5_UI_SETUP_LANGUAGE,&v)==-1 && errno==EPERM && v==255);_exit(0);}
            assert(waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status));
            v=255;assert(Backup_read(A7M5_UI_SETUP_LANGUAGE,&v)==1 && v==0);
        }
        return 0;
    }
    if(!strcmp(argv[1],"wiredfresh")) {
        errno=EDOM;assert(Backup_get_datasize(0x02d50014)==1 && errno==EDOM);
        assert(Backup_read(0x02d50014,&v)==1 && v==0 && errno==EDOM);
        assert(Backup_nread(0x02d50014,&v,2)==-1 && errno==EINVAL);
        assert(Backup_write(0x2d5,0x02d50014,&v)==-1 && errno==EINVAL);
        return 0;
    }
    if(!strcmp(argv[1],"wiredforward")) {
        errno=EDOM;assert(Backup_read(0x02d50014,&v)==-32 && errno==ERANGE && v==0xa5);return 0;
    }
    if(!strcmp(argv[1],"disabled")) {
        errno=EDOM;assert(Backup_read(A7M5_UI_SETUP_REQUEST,&v)==-32 && errno==ERANGE);return 0;
    }
    if(!strcmp(argv[1],"failure")) {
        const char *mode=getenv("M5_TEST_FAIL");
        errno=EDOM;v=1;rc=Backup_write(0x2cf,A7M5_UI_SETUP_REQUEST,&v);
        assert(rc==-1 && errno!=EDOM);
        if(!strcmp(mode,"readback"))assert(errno==EIO);
        if(!strcmp(mode,"result") || !strcmp(mode,"identity"))assert(errno==EPROTO);
        if(!strcmp(mode,"close"))assert(errno==ENOSPC);
        if(!strcmp(mode,"ioctl"))assert(errno==EIO);
        if(!strcmp(mode,"open"))assert(errno==ENOENT);
        return 0;
    }
    if(!strcmp(argv[1],"badprofile")) {
        errno=EDOM;assert(Backup_read(A7M5_UI_SETUP_REQUEST,&v)==-1 && errno==EINVAL && v==0xa5);return 0;
    }
    if(!strcmp(argv[1],"clock")) {
        const char *mode=getenv("M5_TEST_FAIL");wire[16]=2;errno=EDOM;
        rc=osal_snd_sync_direct(0x90013d,wire);
        if(mode && !strcmp(mode,"native")){assert(rc==-1020 && errno==EBUSY);return 0;}
        if(mode){assert(rc==-1024 && errno!=EDOM);return 0;}
        assert(!rc && errno==ENODATA && wire[20]==0xea && !wire[18] && !wire[19]);
        wire[16]=3;errno=EDOM;assert(!osal_snd_sync_direct(0x90013d,wire) && wire[19]==0xfc);
        wire[0]=47;errno=EDOM;assert(osal_snd_sync_direct(0x90013d,wire)==-1024 && errno==EINVAL);
        return 0;
    }
    errno=EDOM;assert(Backup_get_datasize(A7M5_UI_SETUP_REQUEST)==1 && errno==EDOM);
    assert(Backup_read(A7M5_UI_SETUP_REQUEST,&v)==1 && v==0);
    v=1;assert(Backup_write(0x2cf,A7M5_UI_SETUP_REQUEST,&v)==1);v=0;
    assert(Backup_nread(A7M5_UI_SETUP_REQUEST,&v,1)==1 && v==1);
    v=0xa5;errno=EDOM;assert(Backup_nread(A7M5_UI_SETUP_REQUEST,&v,2)==-1 && errno==EINVAL && v==0xa5);
    assert(Backup_nread(A7M5_UI_SETUP_REQUEST,&v,-1)==-1 && v==0xa5);
    assert(Backup_write(0x2cf,A7M5_UI_SETUP_REQUEST,&v)==-1);
    assert(Backup_read(A7M5_UI_SETUP_REQUEST,NULL)==-1 && errno==EFAULT);
    v=2;assert(Backup_write(0x2cf,A7M5_UI_SETUP_REQUEST,&v)==-1 && errno==EINVAL);
    child=fork();assert(child>=0);
    if(!child){v=0;assert(Backup_read(A7M5_UI_SETUP_REQUEST,&v)==1 && v==1);v=0;assert(Backup_write(0x2cf,A7M5_UI_SETUP_REQUEST,&v)==1);_exit(0);}
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status));
    v=255;assert(Backup_read(A7M5_UI_SETUP_REQUEST,&v)==1 && v==0);
    assert(Backup_read(A7M5_UI_SETUP_MIRROR,&v)==1 && v==0);
    assert(Backup_read(A7M5_UI_SETUP_GUIDE,&v)==1 && v==1);
    return 0;
}
''')
    common=['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-I'+str(SRC)]
    subprocess.run(common+['-Wno-misleading-indentation','-shared','-fPIC',str(stub),'-o',str(tmp/'stub.so')],check=True)
    generated=ROOT/'runtime/research/input-batch-impl/generated'
    subprocess.run(common+['-shared','-fPIC','-I'+str(generated),str(ROOT/'source/bootstrap/mwf-memory.c'),
                   str(ROOT/'source/bootstrap/input-config.c'),str(ROOT/'source/bootstrap/ui-setup.c'),
                   str(ROOT/'source/ui/sha256.c'),str(SRC/'monitor.c'),'-ldl','-o',str(tmp/'monitor.so')],check=True)
    subprocess.run(common+[str(main),'-L'+str(tmp),'-l:stub.so','-Wl,-rpath,$ORIGIN','-o',str(tmp/'check')],check=True)
    return tmp


def run_monitor(tmp,mode,**updates):
    state=tmp/'fields.bin';state.write_bytes(bytes([0,0,1,1]+[2]*35+[0,1])+bytes(8))
    env={k:v for k,v in os.environ.items() if not k.startswith(('A7M5_UI_SETUP','M5_TEST_'))}
    env.update(LD_PRELOAD=str(tmp/'monitor.so')+':'+str(tmp/'stub.so'),M5_TEST_STATE=str(state),
               A7M5_UI_SETUP_PROFILE='ui-setup-functional-v1',A7M5_UI_SETUP_CLOCK='virtual-clock-v1',A7M5_UI_SETUP_GENERATION='7')
    env.update(updates)
    subprocess.run([str(tmp/'check'),mode],env=env,check=True,timeout=10)


def test_original_wired_fresh_config_flag(monitor_tools):
    import struct
    data=(ROOT/'runtime/prepared/root/usr/lib/libNetServiceEther.so').read_bytes()
    low,high=(struct.unpack_from('<I',data,offset)[0] for offset in (0xe644,0xe64c))
    assert ((low>>5)&65535)|(((high>>5)&65535)<<16)==0x02d50014
    assert struct.unpack_from('<I',data,0xe654)==(0x7100041f,)  # original expects exactly 1B
    run_monitor(monitor_tools,'wiredfresh',A7M5_UI_SETUP_DEFAULTS='virtual-zero-v1')
    run_monitor(monitor_tools,'wiredforward',A7M5_UI_SETUP_DEFAULTS='')
    run_monitor(monitor_tools,'wiredforward',A7M5_UI_SETUP_PROFILE='strict',A7M5_UI_SETUP_DEFAULTS='virtual-zero-v1')


def test_monitor_exact_ids_native_rc_errno_readback_and_fork(monitor_tools):
    run_monitor(monitor_tools,'success')
    run_monitor(monitor_tools,'disabled',A7M5_UI_SETUP_PROFILE='strict')


@pytest.mark.parametrize('failure',['open','ioctl','readback','result','identity','close'])
def test_monitor_failures_are_not_success(monitor_tools,failure):
    run_monitor(monitor_tools,'failure',M5_TEST_FAIL=failure)


@pytest.mark.parametrize('updates',[{'A7M5_UI_SETUP_CLOCK':''},{'A7M5_UI_SETUP_CLOCK':'rtc'},
                                    {'A7M5_UI_SETUP_GENERATION':'0'},{'A7M5_UI_SETUP_GENERATION':'-1'},
                                    {'A7M5_UI_SETUP_GENERATION':'18446744073709551616'}])
def test_monitor_profile_requires_explicit_valid_clock_and_generation(monitor_tools,updates):
    run_monitor(monitor_tools,'badprofile',**updates)


@pytest.mark.parametrize('failure',['','native','unconsumed','open','ioctl','identity','close'])
def test_clock_admission_native_transport_and_business_error(monitor_tools,failure):
    run_monitor(monitor_tools,'clock',**({'M5_TEST_FAIL':failure} if failure else {}))


def test_monitor_locale_38_records_and_fork_owner(monitor_tools):
    run_monitor(monitor_tools,'locale',A7M5_UI_SETUP_LOCALE='ui-locale-english-v1',
                M5_TEST_MODULE_LOCALE='ui-locale-english-v1')
    run_monitor(monitor_tools,'locale-module-disabled',A7M5_UI_SETUP_LOCALE='ui-locale-english-v1')


@pytest.mark.parametrize('profile',['','disabled','ui-locale-english-v2'])
def test_monitor_locale_disabled_preserves_original_calls(monitor_tools,profile):
    run_monitor(monitor_tools,'locale-forward',A7M5_UI_SETUP_LOCALE=profile,
                M5_TEST_MODULE_LOCALE='ui-locale-english-v1')


def test_monitor_locale_requires_base_profile_too(monitor_tools):
    run_monitor(monitor_tools,'locale-forward',A7M5_UI_SETUP_PROFILE='strict',
                A7M5_UI_SETUP_LOCALE='ui-locale-english-v1',M5_TEST_MODULE_LOCALE='ui-locale-english-v1')


def test_native_build_receipt_and_ordinary_exports():
    import hashlib
    receipt=json.loads((OUT/'build-receipt.json').read_text())
    for path,expected in {**receipt['sources'],**receipt['generated_inputs']}.items():
        assert hashlib.sha256((ROOT/path).read_bytes()).hexdigest()==expected,path
    artifact=receipt['artifact']
    assert hashlib.sha256((ROOT/artifact['path']).read_bytes()).hexdigest()==artifact['sha256']
    assert receipt['status']=='host_and_cross_build_passed'
    assert receipt['all_undefined_ordinary_exports']
    assert receipt['moduleVersion']==4 and receipt['ioctlABI']==1
    assert receipt['media']['source_revision']==2 and receipt['media']['configured_slots']==2
    assert receipt['media']['logical_ids']==['7f4d0001','7f4d0002']
    assert receipt['media']['attribute_indices_by_slot']==[[8,39],[9,39]]
    assert receipt['media']['RM_attributes_66_67_68'] is False
    assert receipt['locale']['count']==38 and receipt['locale']['with_guide_count']==41
    assert len(receipt['locale_assets'])==11
    assert receipt['sourceFreeze']=={**receipt['sources'],**receipt['generated_inputs']}
    assert not receipt['native_module_loaded'] and not receipt['vm_started']
    assert {'jiffies','jiffies64_to_msecs'}<=set(receipt['undefined'])
    assert not any('unreg' in n or 'ktime_get' in n or n.startswith('Backup_') for n in receipt['undefined'])
