"""MP receive observation preserves original bytes/results/errno and sends no completion."""
import os
from pathlib import Path
import subprocess

ROOT=Path(__file__).resolve().parents[1]


def test_mp_receive_observer_is_passive(tmp_path):
    stub=tmp_path/'native.c'
    stub.write_text(r'''
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
static unsigned char packet[128];
static unsigned mode,bytes,origin;
void mock_configure(unsigned next) {
    mode=next; memset(packet,0,sizeof packet);
    bytes=mode==1?4:mode==3?7:39; origin=mode==1?0x831f09d0:mode==2?0x1234:0x929009cf;
    uint32_t type=mode==1?4:1; memcpy(packet,&type,4);
    if(mode!=1) { memcpy(packet+4,&bytes,4); uint32_t id=10,size=2; memcpy(packet+8,&id,4);memcpy(packet+12,&size,4); }
}
void mock_copy(void *out) { memcpy(out,packet,sizeof packet); }
int osal_rcv_msg_tmo(uint32_t q,void **out,int32_t timeout) {
    assert(errno==EDOM && timeout==-1 && q==(mode==1?0x831f09d1:0x831f09d0));
    *out=packet; errno=ENOTTY;return mode==4?-123:0;
}
uint32_t osal_msg_size(void *p) { assert(p==packet);errno=EIO;return bytes; }
uint32_t osal_get_msg_src(void *p) { assert(p==packet);errno=ERANGE;return origin; }
''')
    main=tmp_path/'main.c'
    main.write_text(r'''
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
extern void mock_configure(unsigned),mock_copy(void *);
extern int osal_rcv_msg_tmo(uint32_t,void **,int32_t);
int main(void) {
    for(unsigned mode=0;mode<5;mode++) {
        unsigned char before[128],after[128];void *p=0;
        mock_configure(mode);mock_copy(before);errno=EDOM;
        assert(osal_rcv_msg_tmo(mode==1?0x831f09d1:0x831f09d0,&p,-1)==(mode==4?-123:0));
        assert(p && errno==ENOTTY);mock_copy(after);assert(!memcmp(before,after,128));
    }
    return 0;
}
''')
    flags=['cc','-std=c11','-O2','-Wall','-Wextra','-Werror']
    native,observer,check=tmp_path/'libnative.so',tmp_path/'observer.so',tmp_path/'check'
    subprocess.run(flags+['-shared','-fPIC',str(stub),'-o',str(native)],check=True)
    subprocess.run(flags+['-shared','-fPIC','-fvisibility=hidden',str(ROOT/'source/input/observe.c'),
                         '-ldl','-o',str(observer)],check=True)
    subprocess.run(flags+[str(main),'-L'+str(tmp_path),'-lnative','-Wl,-rpath,$ORIGIN','-o',str(check)],check=True)
    for enabled,count in [('0',0),('1',2),('true',0)]:
        result=subprocess.run([str(check)],env={**os.environ,'LD_PRELOAD':str(observer),
            'A7M5_UI_TRACE_MP':enabled,'A7M5_UI_VIRTUAL_INPUT':'0'},capture_output=True,check=True,timeout=5)
        lines=result.stderr.decode().splitlines();assert len(lines)==count
        if count:
            assert 'queue=831f09d0 source=929009cf size=39 type=1 captured=39' in lines[0]
            assert 'queue=831f09d1 source=831f09d0 size=4 type=4 captured=4 raw=04000000' in lines[1]
            assert all(line.endswith('before_original_dispatch=1') for line in lines)
