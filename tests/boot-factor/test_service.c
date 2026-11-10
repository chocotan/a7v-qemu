// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "core.h"
/* Synthetic domain test vector, deliberately not a cold launch configuration. */
static const bf_u32 fixture[BF_WORDS]={28,8,4,0x89abcdefU,2,1,0,1,2};
static struct bf_actor owner;
static struct bf_state state;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static bf_u32 word(const unsigned char *p)
{
    return (bf_u32)p[0] | (bf_u32)p[1]<<8 | (bf_u32)p[2]<<16 | (bf_u32)p[3]<<24;
}
static void command(unsigned char *body,bf_u32 cmd)
{
    unsigned i;
    memset(body,0x55,BF_BYTES);
    for (i=0;i<4;i++) body[i]=(unsigned char)(cmd>>(i*8));
}
static void rejected(struct bf_state *s,const struct bf_actor *actor,bf_u64 instance,
                     bf_u32 qid,bf_u32 source,unsigned char *body,size_t size,int error)
{
    unsigned char before[BF_BYTES];
    memcpy(before,body,BF_BYTES);
    assert(bf_query(s,instance,actor,qid,source,body,size)==error);
    assert(!memcmp(body,before,BF_BYTES));
    assert(s->last_rc==error);
    assert(s->last_raw_bytes==(size<BF_BYTES ? size : BF_BYTES));
    assert(!memcmp(s->last_raw,before,s->last_raw_bytes));
}
static void setup(struct bf_state *s)
{
    memset(s,0,sizeof(*s));
    assert(!bf_init(s,fixture,BF_WORDS,1,BF_MODEL_TAG,7));
}
static void *thread_query(void *unused)
{
    unsigned char body[BF_BYTES];
    struct bf_actor live=owner;
    (void)unused;
    live.tgid=(bf_u32)getpid();
    command(body,BF_GET);
    assert(!pthread_mutex_lock(&lock));
    assert(!bf_query(&state,7,&live,BF_QID,BF_SOURCE,body,sizeof(body)));
    assert(!memcmp(body,state.record,sizeof(body)));
    assert(!pthread_mutex_unlock(&lock));
    return NULL;
}
static void init_tests(void)
{
    struct bf_state s,before;
    bf_u32 words[BF_WORDS],projected[BF_WORDS],invalid[BF_WORDS]={14,0,0,0,0,2,2,2,3};
    const unsigned checked[]={0,1,2,4,5,6,7,8};
    size_t i;
    memset(&s,0x77,sizeof(s)); before=s;
    assert(bf_init(&s,fixture,0,1,BF_MODEL_TAG,7)==-EINVAL);
    assert(bf_init(&s,fixture,8,1,BF_MODEL_TAG,7)==-EINVAL);
    assert(bf_init(&s,fixture,10,1,BF_MODEL_TAG,7)==-EINVAL);
    assert(bf_init(&s,NULL,9,1,BF_MODEL_TAG,7)==-EINVAL);
    assert(bf_init(NULL,fixture,9,1,BF_MODEL_TAG,7)==-EINVAL);
    assert(bf_init(&s,fixture,9,0,BF_MODEL_TAG,7)==-EPERM);
    assert(bf_init(&s,fixture,9,2,BF_MODEL_TAG,7)==-EPERM);
    assert(bf_init(&s,fixture,9,1,NULL,7)==-EINVAL);
    assert(bf_init(&s,fixture,9,1,"boot-factor-ui-memory-v2",7)==-EINVAL);
    assert(bf_init(&s,fixture,9,1,BF_MODEL_TAG,0)==-EINVAL);
    assert(!memcmp(&s,&before,sizeof(s)));
    for (i=0;i<sizeof(checked)/sizeof(*checked);i++) {
        unsigned at=checked[i];
        memcpy(words,fixture,sizeof(words)); words[at]=invalid[at];
        assert(bf_init(&s,words,9,1,BF_MODEL_TAG,7)==-ERANGE);
        assert(!memcmp(&s,&before,sizeof(s)));
        /* High bits must be checked before any narrower enum projection. */
        words[at]=fixture[at]+0x10000000U;
        assert(bf_init(&s,words,9,1,BF_MODEL_TAG,7)==-ERANGE);
        assert(!memcmp(&s,&before,sizeof(s)));
    }
    setup(&s);
    assert(word(s.record)==BF_GET);
    for (i=0;i<BF_WORDS;i++) assert(word(s.record+4*(i+1))==fixture[i]);
    assert(!bf_project_domains(s.record,BF_BYTES,projected));
    assert(projected[0]==26 && projected[1]==3 && projected[2]==3);
    assert(projected[3]==fixture[3] && projected[4]==1 && projected[5]==1);
    assert(projected[6]==1 && projected[7]==2 && projected[8]==1);
    before=s;
    assert(bf_init(&s,fixture,9,1,BF_MODEL_TAG,7)==-EBUSY);
    assert(!memcmp(&s,&before,sizeof(s)));
    memset(&s,0,sizeof(s));
    memcpy(words,fixture,sizeof(words)); words[3]=0xffffffffU;
    assert(!bf_init(&s,words,9,1,BF_MODEL_TAG,7));
    assert(word(s.record+16)==0xffffffffU); /* no invented physical key_level restriction */
    assert(bf_project_domains(NULL,BF_BYTES,projected)==0xffffffffU);
    assert(bf_model_matches(BF_UI_MODEL,sizeof(BF_UI_MODEL)));
    assert(!bf_model_matches(BF_UI_MODEL,sizeof(BF_UI_MODEL)-1));
    assert(!bf_model_matches(BF_UI_MODEL,sizeof(BF_UI_MODEL)+1));
    assert(!bf_model_matches(NULL,sizeof(BF_UI_MODEL)));
    { char model[]=BF_UI_MODEL; model[0]='x'; assert(!bf_model_matches(model,sizeof(model))); }
}
static void query_tests(void)
{
    unsigned char body[BF_BYTES],unchanged_record[BF_BYTES];
    struct bf_actor live;
    pthread_t thread;
    pid_t child;
    int status;
    unsigned i;
    setup(&state);
    owner=(struct bf_actor){(bf_u32)getpid(),123456789,123456999,0x123456,0x789abc};
    memcpy(unchanged_record,state.record,BF_BYTES);
    command(body,BF_GET);
    rejected(&state,&owner,7,BF_QID,BF_SOURCE^1,body,BF_BYTES,-EPROTO);
    rejected(&state,&owner,7,BF_QID^1,BF_SOURCE,body,BF_BYTES,-EPROTO);
    rejected(&state,&owner,8,BF_QID,BF_SOURCE,body,BF_BYTES,-ESTALE);
    for (i=0;i<BF_BYTES;i++) rejected(&state,&owner,7,BF_QID,BF_SOURCE,body,i,-EMSGSIZE);
    rejected(&state,&owner,7,BF_QID,BF_SOURCE,body,BF_BYTES+1,-EMSGSIZE);
    assert(bf_query(&state,7,&owner,BF_QID,BF_SOURCE,NULL,BF_BYTES)==-EMSGSIZE);
    command(body,0x00920113U); /* original SET has side effects and stays unsupported */
    rejected(&state,&owner,7,BF_QID,BF_SOURCE,body,BF_BYTES,-EOPNOTSUPP);
    assert(!state.bound);
    command(body,BF_GET);
    live=owner; live.mm_cookie=0;
    rejected(&state,&live,7,BF_QID,BF_SOURCE,body,BF_BYTES,-EPERM);
    assert(!state.bound);
    assert(!bf_query(&state,7,&owner,BF_QID,BF_SOURCE,body,BF_BYTES));
    assert(!memcmp(body,unchanged_record,BF_BYTES) && state.bound);
    assert(state.last_raw[4]==0x55 && state.last_raw[39]==0x55);
    memset(body,0xa5,BF_BYTES); body[0]=0x11;body[1]=0x01;body[2]=0x92;body[3]=0;
    assert(!bf_query(&state,7,&owner,BF_QID,BF_SOURCE,body,BF_BYTES));
    assert(!memcmp(body,unchanged_record,BF_BYTES));
    assert(!pthread_create(&thread,NULL,thread_query,NULL));
    assert(!pthread_join(thread,NULL));
    command(body,BF_GET);
    live=owner;live.mm_cookie++; /* exec: same TGID/starttime, replaced mm */
    rejected(&state,&live,7,BF_QID,BF_SOURCE,body,BF_BYTES,-EPERM);
    live=owner;live.leader_cookie++; /* de_thread identity changes */
    rejected(&state,&live,7,BF_QID,BF_SOURCE,body,BF_BYTES,-EPERM);
    live=owner;live.start_time_ns++;
    rejected(&state,&live,7,BF_QID,BF_SOURCE,body,BF_BYTES,-EPERM);
    live=owner;live.start_boottime_ns++;
    rejected(&state,&live,7,BF_QID,BF_SOURCE,body,BF_BYTES,-EPERM);
    assert(!bf_actor_matches(NULL,&owner) && !bf_actor_matches(&owner,NULL));
    child=fork();assert(child>=0);
    if (!child) {
        live=owner;live.tgid=(bf_u32)getpid();
        rejected(&state,&live,7,BF_QID,BF_SOURCE,body,BF_BYTES,-EPERM);
        _exit(0);
    }
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
    assert(!memcmp(state.record,unchanged_record,BF_BYTES));
    assert(state.gets==3 && state.requests==state.gets+state.rejected);
}
static void stop_tests(void)
{
    struct bf_state s;
    unsigned char body[BF_BYTES];
    setup(&s);command(body,BF_GET);
    assert(!bf_queue_available(0,0,0,1));
    assert(!bf_queue_available(1,0,0,0));
    assert(!bf_queue_available(0,1,0,0));
    assert(bf_queue_available(0,0,1,0));
    assert(!bf_queue_available(0,0,2,0));
    assert(!bf_queue_available(0,0,1,1));
    assert(!bf_queue_available(1,0,1,0));
    assert(!bf_queue_available(0,1,1,0));
    assert(bf_queue_available(0,0,0,0));
    assert(bf_stop_finish(&s,0,0)==-EINVAL);
    assert(bf_stop_begin(&s,1)==-EBUSY && !s.stopping && s.active);
    assert(!bf_stop_begin(&s,0));
    rejected(&s,&owner,7,BF_QID,BF_SOURCE,body,BF_BYTES,-ESHUTDOWN);
    assert(!bf_stop_finish(&s,0,0) && !s.active);
    assert(bf_stop_begin(&s,0)==-ENODEV);
    setup(&s);assert(!bf_stop_begin(&s,0));
    assert(bf_stop_finish(&s,-EIO,0)==-EIO && s.quarantined && s.active);
    assert(bf_stop_begin(&s,0)==-EIO);
    assert(bf_stop_finish(&s,0,0)==-EIO && s.quarantined && s.active);
    setup(&s);assert(!bf_stop_begin(&s,0));
    assert(bf_stop_finish(&s,0,1)==-EBUSY && s.quarantined && s.active);
}
int main(void)
{
    init_tests(); query_tests(); stop_tests();
    puts("BOOT_FACTOR_HOST_PASS count domains high_bits source size poison same_tgid_thread fork exec_identity repeated_get stop no_error_body_write");
    return 0;
}
