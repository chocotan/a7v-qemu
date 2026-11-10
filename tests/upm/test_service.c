// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include "battery_contract.h"
#include "delivery.h"
#include "policy.h"

static struct bc_actor owner;
struct fake {
    struct bc_state *state;
    int ready_rc,alloc_rc,send_rc,free_rc,partial_alloc,nested;
    unsigned allocations,service_frees,receiver_frees,outstanding,sends,ready_calls;
    bc_u32 received[4];
};
static int ready(void *p)
{
    struct fake *f=p; f->ready_calls++; return f->ready_rc;
}
static int allocate(void *p,bc_u32 qid,void **body,unsigned bytes)
{
    struct fake *f=p; unsigned char *b;
    assert(qid==BC_QID && bytes==16 && !*body);
    if (f->alloc_rc && !f->partial_alloc) return f->alloc_rc;
    b=calloc(1,bytes+4); assert(b); *body=b+4;
    f->allocations++; f->outstanding++;
    return f->alloc_rc;
}
static void set_source(void *p,void *body,bc_u32 source)
{
    (void)p; assert(source==BC_SOURCE); memcpy((char *)body-4,&source,4);
}
static int release(void *p,bc_u32 qid,void *body)
{
    struct fake *f=p; assert(qid==BC_QID && body && f->outstanding);
    if (f->free_rc) return f->free_rc;
    free((char *)body-4); f->service_frees++; f->outstanding--; return 0;
}
static int send(void *p,bc_u32 qid,void *body)
{
    struct fake *f=p; bc_u32 source;
    assert(qid==BC_QID && body && f->outstanding);
    memcpy(&source,(char *)body-4,4); assert(source==BC_SOURCE);
    memcpy(f->received,body,16); f->sends++;
    assert(f->received[0]==0x920112 || f->received[0]==0x920113);
    assert(f->received[1]==0 && f->received[2]==BC_BKID);
    if (f->send_rc) return f->send_rc;
    if (f->nested) {
        struct bc_notify none;
        bc_u32 get[4]={0x920111,0,BC_BKID,0};
        assert(!bc_dispatch(f->state,&owner,BC_QID,BC_SOURCE,get,16,&none));
        assert(!none.present && !get[1] && get[3]==f->received[3]);
        assert(bc_del(f->state,&owner,BC_BKID)==-EBUSY);
        assert(bc_change_level(f->state,&owner,2)==-EBUSY);
    }
    /* Successful transfer is released by this test's receiver, never delivery.c. */
    free((char *)body-4); f->receiver_frees++; f->outstanding--; return 0;
}
static const struct bc_transport transport={ready,allocate,set_source,send,release};
static int request(struct bc_state *s,bc_u32 command,struct bc_notify *n,bc_u32 *result)
{
    bc_u32 w[4]={command,0,BC_BKID,0}; int rc;
    if (command==0x920118 || command==0x920119) w[3]=BC_SOURCE;
    rc=bc_dispatch(s,&owner,BC_QID,BC_SOURCE,w,sizeof(w),n);
    assert((int32_t)w[1]==rc);
    if (result) *result=w[3];
    return rc;
}
static int deliver(struct bc_state *s,struct bc_notify *n,struct fake *f,void **retained)
{
    int rc=bc_deliver(n,retained,&transport,f);
    assert(bc_notify_finish(s,&owner,n->token,rc,*retained!=NULL)==rc);
    return rc;
}
static void *thread_read(void *p)
{
    struct bc_state *s=p; struct bc_actor actor=owner; bc_u32 status;
    actor.tgid=(bc_u32)getpid(); assert(!bc_get(s,&actor,0,BC_BKID,&status));
    return NULL;
}
int main(void)
{
    struct bc_state s,before;
    struct bc_actor stranger;
    struct bc_notify n,none;
    struct fake f={0};
    void *retained=NULL;
    bc_u32 status,w[4];
    unsigned previous,lo,hi,percent,cases=0,allocations;
    unsigned char raw[66];
    size_t lengths[]={0,1,4,7,8,12,15,17,32};
    unsigned i; pid_t child; int wait_status; pthread_t thread;
    owner=(struct bc_actor){.tgid=(bc_u32)getpid(),.start_time_ns=11,.start_boottime_ns=17,
        .leader_cookie=0x100,.mm_cookie=0x200};
    assert(!bc_model_matches(NULL,sizeof(BC_UI_MODEL)));
    assert(bc_model_matches(BC_UI_MODEL,sizeof(BC_UI_MODEL)));
    assert(!bc_model_matches(BC_UI_MODEL,sizeof(BC_UI_MODEL)-1));
    assert(!bc_model_matches(BC_UI_MODEL,sizeof(BC_UI_MODEL)+1));
    { char bad[]=BC_UI_MODEL; bad[sizeof(bad)-1]='x'; assert(!bc_model_matches(bad,sizeof(bad))); }
    assert(bc_queue_ready(0,1,0,1) && bc_queue_ready(0,1,1,1));
    assert(!bc_queue_ready(1,1,0,1) && !bc_queue_ready(0,0,0,1));
    assert(!bc_queue_ready(0,2,0,1) && !bc_queue_ready(0,1,2,1) && !bc_queue_ready(0,1,0,0));
    assert(bc_init(&s,101,20,30)==BC_BAD && bc_init(&s,64,31,30)==BC_BAD);
    assert(!bc_init(&s,64,20,30));
    assert(bc_get(&s,&owner,0,BC_BKID,&status)==BC_UNAVAILABLE);
    assert(!request(&s,0x920118,&n,NULL) && s.sub.live && !n.present && s.sub.status==1);
    before=s;
    assert(bc_add(&s,&owner,0,BC_BKID)==BC_UNAVAILABLE && !memcmp(&s,&before,sizeof(s)));
    assert(bc_add(&s,&owner,0,BC_BKID+1)==BC_UNAVAILABLE && !memcmp(&s,&before,sizeof(s)));
    assert(bc_add(&s,&owner,1,BC_BKID)==BC_UNAVAILABLE && !memcmp(&s,&before,sizeof(s)));
    assert(!request(&s,0x920111,&n,&status) && status==2 && !n.present && s.sub.status==1);
    assert(!request(&s,0x920112,&n,NULL) && n.present && s.pending && s.in_flight);
    assert(n.qid==BC_QID && n.source==BC_SOURCE && n.words[0]==0x920112 && n.words[1]==0);
    assert(bc_notify_finish(&s,&owner,n.token+1,0,0)==-ESTALE && s.in_flight);
    f.state=&s; f.nested=1;
    assert(!deliver(&s,&n,&f,&retained) && !retained && !s.pending && s.delivered==1);
    assert(f.outstanding==0 && f.service_frees==0 && f.receiver_frees==1);
    allocations=f.allocations;
    assert(!request(&s,0x920112,&n,NULL) && !n.present && f.allocations==allocations);
    assert(!request(&s,0x920113,&n,NULL) && !n.present);
    assert(!bc_change_level(&s,&owner,19));
    assert(!request(&s,0x920111,&none,&status) && status==3 && s.sub.status==2);
    assert(!request(&s,0x920112,&n,NULL) && n.present && n.words[3]==3);
    assert(!deliver(&s,&n,&f,&retained) && s.sub.status==3);
    assert(!bc_change_level(&s,&owner,29));
    assert(!request(&s,0x920112,&n,NULL) && !n.present);
    assert(!request(&s,0x920111,&none,&status) && status==3);
    assert(!bc_change_level(&s,&owner,30));
    assert(!request(&s,0x920113,&n,NULL) && n.present && n.words[3]==2);
    f.ready_rc=BC_NO_CONSUMER;
    assert(deliver(&s,&n,&f,&retained)==BC_NO_CONSUMER && s.pending && !s.in_flight);
    assert(!retained && !f.outstanding);
    assert(bc_change_level(&s,&owner,64)==-EBUSY);
    assert(request(&s,0x920112,&none,NULL)==-EBUSY && !none.present);
    assert(!request(&s,0x920111,&none,&status) && status==2);
    f.ready_rc=0; f.alloc_rc=-ENOMEM;
    assert(!request(&s,0x920113,&n,NULL) && n.present);
    assert(deliver(&s,&n,&f,&retained)==-ENOMEM && s.pending && !f.outstanding);
    f.partial_alloc=1;
    assert(!request(&s,0x920113,&n,NULL));
    assert(deliver(&s,&n,&f,&retained)==-ENOMEM && !retained && !f.outstanding);
    f.partial_alloc=0; f.alloc_rc=0; f.send_rc=-EIO;
    assert(!request(&s,0x920113,&n,NULL));
    assert(deliver(&s,&n,&f,&retained)==-EIO && s.pending && !retained && !f.outstanding);
    f.free_rc=-EFAULT;
    assert(!request(&s,0x920113,&n,NULL));
    assert(deliver(&s,&n,&f,&retained)==-EFAULT && retained && f.outstanding==1 && s.native_retained);
    allocations=f.allocations;
    assert(bc_del(&s,&owner,BC_BKID)==-EBUSY);
    assert(!request(&s,0x920113,&n,NULL));
    assert(deliver(&s,&n,&f,&retained)==-EFAULT && f.allocations==allocations && f.outstanding==1);
    f.free_rc=0; f.send_rc=0;
    assert(!request(&s,0x920113,&n,NULL));
    assert(!deliver(&s,&n,&f,&retained) && !retained && !f.outstanding && !s.native_retained);
    assert(f.allocations==f.service_frees+f.receiver_frees);
    stranger=owner; stranger.tgid++;
    assert(bc_get(&s,&stranger,0,BC_BKID,&status)==-EPERM);
    assert(bc_del(&s,&stranger,BC_BKID)==-EPERM);
    assert(bc_change_level(&s,&stranger,1)==-EPERM);
    stranger=owner; stranger.start_time_ns++; assert(!bc_actor_matches(&owner,&stranger));
    stranger=owner; stranger.start_boottime_ns++; assert(!bc_actor_matches(&owner,&stranger));
    stranger=owner; stranger.mm_cookie++; assert(!bc_actor_matches(&owner,&stranger));
    stranger=owner; stranger.leader_cookie++; assert(!bc_actor_matches(&owner,&stranger));
    child=fork(); assert(child>=0);
    if (!child) { stranger=owner; stranger.tgid=(bc_u32)getpid();
        assert(bc_get(&s,&stranger,0,BC_BKID,&status)==-EPERM); _exit(0); }
    assert(waitpid(child,&wait_status,0)==child && WIFEXITED(wait_status) && !WEXITSTATUS(wait_status));
    assert(!pthread_create(&thread,NULL,thread_read,&s) && !pthread_join(thread,NULL));
    for (i=0;i<sizeof(lengths)/sizeof(lengths[0]);i++) {
        memset(raw,0xa5,sizeof(raw));
        w[0]=0x920111; w[1]=0; w[2]=BC_BKID; w[3]=0; memcpy(raw+1,w,16);
        assert(bc_dispatch(&s,&owner,BC_QID,BC_SOURCE,raw+1,lengths[i],&n)==BC_BAD && !n.present);
        assert(raw[0]==0xa5 && raw[65]==0xa5 && s.sub.live);
    }
    w[0]=0x920111; w[1]=0; w[2]=BC_BKID; w[3]=0;
    assert(bc_dispatch(&s,&owner,BC_QID,0,w,16,&n)==-EPERM && !n.present);
    w[1]=0;
    assert(bc_dispatch(&s,&owner,BC_UPDATE_QID,BC_SOURCE,w,16,&n)==BC_BAD && !n.present);
    w[0]=0x920114; w[1]=0; w[2]=0; w[3]=0;
    assert(bc_dispatch(&s,&owner,BC_QID,BC_SOURCE,w,16,&n)==-EOPNOTSUPP && !n.present);
    w[0]=0xbad; w[1]=0; w[2]=BC_BKID; w[3]=0;
    assert(bc_dispatch(&s,&owner,BC_QID,BC_SOURCE,w,16,&n)==-EOPNOTSUPP && !n.present);
    w[0]=0x920118; w[1]=0; w[2]=BC_BKID; w[3]=0;
    assert(bc_dispatch(&s,&owner,BC_QID,BC_SOURCE,w,16,&n)==BC_BAD);
    assert(!request(&s,0x920119,&n,NULL) && !s.sub.live && !s.pending && !n.present);
    assert(request(&s,0x920119,&n,NULL)==BC_BAD);
    stranger=owner; stranger.tgid++;
    assert(!bc_add(&s,&stranger,0,BC_BKID) && s.generation==2);
    assert(bc_get(&s,&owner,0,BC_BKID,&status)==-EPERM);
    assert(!bc_del(&s,&stranger,BC_BKID));
    assert(!bc_add(&s,&owner,0,BC_BKID));
    assert(!request(&s,0x920112,&n,NULL)); f.send_rc=-EIO;
    assert(deliver(&s,&n,&f,&retained)==-EIO && s.pending && !retained);
    assert(!request(&s,0x920119,&none,NULL) && !s.pending);
    for (previous=1;previous<=3;previous++)
        for (lo=0;lo<=100;lo+=10)
            for (hi=lo;hi<=100;hi+=10)
                for (percent=0;percent<=100;percent++) {
                    s.level=percent; s.sub=(struct bc_subscription){BC_BKID,0,hi,lo,previous,1};
                    assert(!bc_evaluate(&s,&s.sub,&status));
                    assert(status==(percent<(previous==3?hi:lo) ? 3u : 2u)); cases++;
                }
    printf("UPM_HOST_PASS hysteresis=%u allocations=%u service_frees=%u receiver_frees=%u outstanding=%u\n",
        cases,f.allocations,f.service_frees,f.receiver_frees,f.outstanding);
    puts("fork/thread actual; exec/pid reuse scalar cases modeled; GUI=0 power_hw=0 guest=0");
    return 0;
}
