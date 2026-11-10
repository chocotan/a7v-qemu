#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "input_abi.h"
extern int osal_rcv_msg_tmo(uint32_t,void **,int32_t);
extern void mock_configure(int,uint32_t,int);
extern unsigned mock_size_reads(void),mock_source_reads(void),mock_receives(void);
extern int32_t mock_timeout(void);
int main(void)
{
    void *message=NULL;
    errno=ECHILD;
    assert(osal_rcv_msg_tmo(0x123,&message,INT32_MIN)==0 && message==(void *)1);
    assert(errno==ENOTTY && mock_timeout()==INT32_MIN && !mock_size_reads());
    mock_configure(-123,32,0);
    assert(osal_rcv_msg_tmo(M5_ORIGINAL_INPUT_QUEUE,&message,INT32_MAX)==-123);
    assert(errno==ENOTTY && mock_timeout()==INT32_MAX && !mock_size_reads());
    mock_configure(0,32,1);
    assert(osal_rcv_msg_tmo(M5_ORIGINAL_INPUT_QUEUE,&message,-1)==0 && !message);
    assert(errno==ENOTTY && !mock_size_reads());
    mock_configure(0,31,0);
    assert(osal_rcv_msg_tmo(M5_ORIGINAL_INPUT_QUEUE,&message,0)==0);
    assert(errno==ENOTTY && mock_size_reads()==1 && !mock_source_reads());
    mock_configure(0,32,0);
    for (int i=0;i<70;++i) {
        assert(osal_rcv_msg_tmo(M5_ORIGINAL_INPUT_QUEUE,&message,-1)==0);
        assert(errno==ENOTTY && mock_timeout()==-1);
        struct m5_infra_input_event32 expected={.event_code=0x1ab,.status=1};
        assert(!memcmp(message,&expected,32));
    }
    assert(mock_source_reads()==64 && mock_size_reads()==65 && mock_receives()==74);
    puts("PASS observer: real RTLD_NEXT, int32 timeout extremes, unchanged result/body/errno, 64-record cap");
    return 0;
}
