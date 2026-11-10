#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include "input_abi.h"

static struct m5_infra_input_event32 packet = {.event_code=0x1ab,.status=1};
static int configured_rc, configured_null;
static uint32_t configured_size=32;
static unsigned size_reads,source_reads,receives;
static int32_t last_timeout;
void mock_configure(int rc,uint32_t size,int null_reply)
{ configured_rc=rc; configured_size=size; configured_null=null_reply; }
unsigned mock_size_reads(void) { return size_reads; }
unsigned mock_source_reads(void) { return source_reads; }
unsigned mock_receives(void) { return receives; }
int32_t mock_timeout(void) { return last_timeout; }
int osal_rcv_msg_tmo(uint32_t id,void **out,int32_t timeout)
{
    ++receives; last_timeout=timeout;
    if (out) *out=configured_null ? NULL : configured_rc || id!=M5_ORIGINAL_INPUT_QUEUE ? (void *)1 : &packet;
    errno=ENOTTY;
    return configured_rc;
}
uint32_t osal_msg_size(void *p)
{ assert(p==&packet); ++size_reads; errno=EIO; return configured_size; }
uint32_t osal_get_msg_src(void *p)
{ assert(p==&packet); ++source_reads; errno=ERANGE; return M5_ORIGINAL_INPUT_QUEUE; }
