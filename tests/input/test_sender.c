#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sender.h"

static unsigned allocations, sends, frees, waits, fail_allocate, fail_send;
static int fail_free, fail_wait, null_allocation, dirty_failure;
static unsigned char *owned;
static unsigned char delivered[32];
static int allocate_message(uint32_t q, void **p, uint32_t size, int32_t mode)
{
    assert(q == M5_ORIGINAL_INPUT_QUEUE && size == 32 && mode == 1 && !*p);
    ++allocations;
    if (fail_allocate == allocations) {
        if (dirty_failure) *p = (void *)1;
        return -12;
    }
    if (null_allocation) return 0;
    assert(!owned);
    owned = malloc(56);
    assert(owned);
    memset(owned,0xa5,56);
    *p = owned+24;
    return 0;
}
static void set_source(void *p, uint32_t q)
{
    assert(owned && p == owned+24 && q == M5_ORIGINAL_INPUT_QUEUE);
    memcpy((unsigned char *)p-12,&q,4);
}
static int send_message(uint32_t q, void *p)
{
    uint32_t source;
    assert(q == M5_ORIGINAL_INPUT_QUEUE && owned && p == owned+24);
    memcpy(&source,(unsigned char *)p-12,4);
    assert(source == q);
    ++sends;
    if (fail_send == sends) return -99;
    memcpy(delivered,p,32);
    /* Native ownership transfers here; poison/free before returning to catch reads. */
    free(owned);
    owned = NULL;
    return 0;
}
static int free_message(uint32_t q, void *p)
{
    assert(q == M5_ORIGINAL_INPUT_QUEUE && owned && p == owned+24);
    ++frees;
    if (fail_free) return -88;
    free(owned);
    owned = NULL;
    return 0;
}
static int wait_key(void)
{
    assert(sends == 1 && delivered[8] == 1);
    ++waits;
    errno = EINTR;
    return fail_wait ? -1 : 0;
}
static void reset(void)
{
    assert(!owned);
    allocations=sends=frees=waits=fail_allocate=fail_send=0;
    fail_free=fail_wait=null_allocation=dirty_failure=0;
    memset(delivered,0,sizeof delivered);
}
int main(void)
{
    const struct m5_native_sender api = {allocate_message,set_source,send_message,free_message};
    const uint32_t keys[] = {0x1ab,0x1ac,3,0x30,0x15,0x1af};
    struct m5_edge_result edge;
    struct m5_pair_result pair;
    unsigned packets=0;
    for (unsigned i=0;i<6;++i) for (int state=0;state<2;++state) {
        reset();
        assert(m5_key_edge(&api,keys[i],state,&edge) == 0);
        unsigned char expected[32]={0};
        expected[0]=(unsigned char)keys[i]; expected[1]=(unsigned char)(keys[i]>>8);
        expected[8]=(unsigned char)state;
        assert(!memcmp(expected,delivered,32));
        assert(edge.owner == M5_TRANSFERRED && sends == 1 && frees == 0 && !owned);
        ++packets;
    }
    reset(); assert(m5_key_edge(&api,0x0201000f,1,&edge)==2 && !allocations);
    assert(m5_key_edge(&api,0x1ab,2,&edge)==2 && !allocations);
    assert(m5_key_edge(NULL,0x1ab,1,&edge)==2 && !allocations);
    reset(); fail_allocate=1;
    assert(m5_key_edge(&api,0x1ab,1,&edge)==4 && edge.allocation_rc==-12 && !sends && !frees);
    reset(); fail_allocate=1; dirty_failure=1;
    assert(m5_key_edge(&api,0x1ab,1,&edge)==4 && edge.owner==M5_OWNER_UNKNOWN && !frees);
    reset(); null_allocation=1;
    assert(m5_key_edge(&api,0x1ab,1,&edge)==8 && !sends && !frees);
    reset(); fail_send=1;
    assert(m5_key_edge(&api,0x1ab,1,&edge)==5 && edge.send_rc==-99 && frees==1 && !owned);
    reset(); fail_send=1; fail_free=1;
    assert(m5_key_edge(&api,0x1ab,1,&edge)==6 && edge.cleanup_rc==-88 && edge.owner==M5_CALLER_OWNS && owned);
    free(owned); owned=NULL;
    reset(); assert(m5_key_pair(&api,0x1ab,wait_key,&pair)==0);
    assert(allocations==2 && sends==2 && waits==1 && !frees && pair.off_attempted && delivered[8]==0);
    reset(); fail_allocate=1;
    assert(m5_key_pair(&api,0x1ab,wait_key,&pair)==4 && !pair.off_attempted && !waits);
    reset(); fail_allocate=2;
    assert(m5_key_pair(&api,0x1ab,wait_key,&pair)==9 && pair.off_attempted && pair.off.result==4);
    assert(pair.on.owner==M5_TRANSFERRED && pair.off.owner!=M5_TRANSFERRED);
    reset(); fail_send=2;
    assert(m5_key_pair(&api,0x1ab,wait_key,&pair)==9 && pair.off.send_rc==-99 && frees==1);
    reset(); fail_send=2; fail_free=1;
    assert(m5_key_pair(&api,0x1ab,wait_key,&pair)==9 && pair.off.owner==M5_CALLER_OWNS);
    free(owned); owned=NULL;
    reset(); fail_wait=1;
    assert(m5_key_pair(&api,0x1ab,wait_key,&pair)==7 && pair.wait_errno==EINTR);
    assert(pair.off_attempted && pair.off.owner==M5_TRANSFERRED && delivered[8]==0);
    puts("PASS sender: 12 exact packets; allocator/send/free/ownership/release failure and interrupted delay");
    assert(packets==12);
    return 0;
}
