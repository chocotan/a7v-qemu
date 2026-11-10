/* SPDX-License-Identifier: GPL-2.0-only */
#define _POSIX_C_SOURCE 200809L
#include "abi.h"
#include "../../bootstrap/input-config.h"
#include <virtual_input_config_generated.h>
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
/* Real PID/fork; the other scalar actor cookies deliberately model kernel identity. */
static struct vp_actor actor(void)
{
    struct vp_actor a={(vp_u32)getpid(),11,13,3,17,19};
    return a;
}
static unsigned checks,status_frees;
#define CHECK(x) do { checks++; assert(x); } while (0)
#define KEY_CODE(name,code) code,
static const vp_u32 keys[]={VP_KEY_ROWS(KEY_CODE)};
#undef KEY_CODE
struct message { vp_u32 source; struct vp_edge body; };
struct fixture {
    struct vp_state state;
    struct vp_actor actor;
    pthread_mutex_t state_lock,queue_lock;
    pthread_cond_t changed;
    pthread_t consumer;
    struct message *queued,*leaked;
    unsigned consumed,allocated,released,receiver_freed,sends,live_checks,status_allocated,status_freed;
    int stop,alloc_fail,free_fail,send_fail,ambiguous,receiver_missing,disappear_at;
    struct vp_edge last;
};
static struct vp_status request(vp_u32 key)
{
    struct vp_status q={0,{key,0x123,0x456,0x789,0xabc}};
    return q; /* Original getter can inherit nonzero boot-record fields. */
}
static void status_consumer(void *body,void *opaque)
{
    struct fixture *f=opaque;
    pthread_mutex_lock(&f->state_lock);
    (void)vp_sync_reply(&f->state,&f->actor,f->state.qid,VP_GETTER_SOURCE,body,24);
    pthread_mutex_unlock(&f->state_lock);
}
static int sync_status(struct fixture *f,struct vp_status *request_body)
{
    struct vp_status *borrowed=malloc(24);
    assert(borrowed); f->status_allocated++;
    memcpy(borrowed,request_body,24);
    status_consumer(borrowed,f); /* void callback; transport cannot return its errno. */
    memcpy(request_body,borrowed,24);
    free(borrowed); f->status_freed++; /* Only synchronous caller releases. */
    return 0;
}
static void *consumer(void *opaque)
{
    struct fixture *f=opaque;
    pthread_mutex_lock(&f->queue_lock);
    for (;;) {
        struct message *m;
        struct vp_status q,before;
        while (!f->queued && !f->stop) pthread_cond_wait(&f->changed,&f->queue_lock);
        if (!f->queued && f->stop) break;
        m=f->queued; f->queued=NULL;
        pthread_mutex_unlock(&f->queue_lock);
        assert(m->source==f->state.qid && m->source!=VP_GETTER_SOURCE && m->source!=VP_RECV_QID);
        f->last=m->body;
        q=request(m->body.key_code); before=q;
        pthread_mutex_lock(&f->state_lock);
        assert(vp_query(&f->state,&f->actor,f->state.qid,VP_GETTER_SOURCE,&q,24)==-EAGAIN);
        assert(!memcmp(&q,&before,24));
        pthread_mutex_unlock(&f->state_lock);
        /* Original transport returns 0 while business result is UNKNOWN, never released. */
        assert(!sync_status(f,&q));
        assert(f->state.last_status_error==-EAGAIN);
        assert(q.phy.status==VP_STATUS_UNKNOWN && q.opcode==before.opcode && q.phy.key_code==before.phy.key_code);
        before.phy.status=VP_STATUS_UNKNOWN;
        assert(!memcmp(&q,&before,24));
        free(m); /* Actual receiver reads and frees before send returns. */
        pthread_mutex_lock(&f->queue_lock);
        f->receiver_freed++; f->consumed++; pthread_cond_broadcast(&f->changed);
    }
    pthread_mutex_unlock(&f->queue_lock);
    return NULL;
}
static int receiver_live(void *opaque)
{
    struct fixture *f=opaque;
    f->live_checks++;
    return f->receiver_missing || (f->disappear_at && f->live_checks>=(unsigned)f->disappear_at) ? -ENODEV:0;
}
static int allocate(void *opaque,vp_u32 qid,void **out,unsigned bytes)
{
    struct fixture *f=opaque;
    struct message *m;
    CHECK(qid==VP_RECV_QID && bytes==16);
    if (f->alloc_fail) return -ENOMEM;
    m=malloc(sizeof(*m)); CHECK(m!=NULL);
    m->source=VP_GETTER_SOURCE; memset(&m->body,0xcc,sizeof(m->body));
    *out=&m->body; f->allocated++;
    return 0;
}
static struct message *message(void *body)
{ return (struct message *)((char *)body - offsetof(struct message,body)); }
static void source(void *opaque,void *body,vp_u32 value)
{
    struct fixture *f=opaque;
    CHECK(value==f->state.qid && value!=VP_GETTER_SOURCE && value!=VP_RECV_QID);
    message(body)->source=value;
}
static enum vp_outcome send_message(void *opaque,vp_u32 qid,void *body,int *rc)
{
    struct fixture *f=opaque;
    unsigned target;
    CHECK(qid==VP_RECV_QID); f->sends++;
    if (f->send_fail) { *rc=-EIO; return VP_NOT_ENQUEUED; }
    pthread_mutex_lock(&f->queue_lock);
    assert(!f->queued); target=f->consumed+1;
    f->queued=message(body); pthread_cond_broadcast(&f->changed);
    while (f->consumed<target) pthread_cond_wait(&f->changed,&f->queue_lock);
    pthread_mutex_unlock(&f->queue_lock);
    *rc=f->ambiguous ? -ETIMEDOUT:0;
    return f->ambiguous ? VP_SEND_UNCERTAIN:VP_ENQUEUED;
}
static int release_message(void *opaque,vp_u32 qid,void *body)
{
    struct fixture *f=opaque;
    CHECK(qid==VP_RECV_QID);
    if (f->free_fail) { f->leaked=message(body); return -EIO; }
    free(message(body)); f->released++;
    return 0;
}
static const struct vp_transport transport={receiver_live,allocate,source,send_message,release_message};
static void init(struct fixture *f)
{
    memset(f,0,sizeof(*f)); f->actor=actor();
    CHECK(!pthread_mutex_init(&f->state_lock,NULL)); CHECK(!pthread_mutex_init(&f->queue_lock,NULL));
    CHECK(!pthread_cond_init(&f->changed,NULL));
    CHECK(!vp_init(&f->state,A7M5_INPUT_STATUS_QID));
    CHECK(!pthread_create(&f->consumer,NULL,consumer,f));
    CHECK(!vp_attach(&f->state,(unsigned long)&f->consumer));
    CHECK(!vp_bind_reader(&f->state,&f->actor)); CHECK(!vp_open(&f->state,&f->actor));
    CHECK(!vp_activate(&f->state,&f->actor,29,VP_MAIN_RECV_READY));
}
static void done(struct fixture *f)
{
    pthread_mutex_lock(&f->queue_lock); f->stop=1;
    pthread_cond_broadcast(&f->changed); pthread_mutex_unlock(&f->queue_lock);
    CHECK(!pthread_join(f->consumer,NULL));
    CHECK(f->allocated==f->receiver_freed+f->released+(f->leaked!=NULL));
    CHECK(f->status_allocated==f->status_freed); status_frees+=f->status_freed;
    /* Only the host harness can reclaim this quarantined fixture allocation. */
    if (f->leaked) free(f->leaked);
    CHECK(!pthread_cond_destroy(&f->changed));
    CHECK(!pthread_mutex_destroy(&f->queue_lock)); CHECK(!pthread_mutex_destroy(&f->state_lock));
}
static int edge(struct fixture *f,vp_u32 key,vp_i32 value)
{
    struct vp_edge e={key,0,value,0}; struct vp_result result;
    vp_u64 token=0; int rc;
    pthread_mutex_lock(&f->state_lock);
    rc=vp_prepare(&f->state,&f->actor,29,&e,&token);
    pthread_mutex_unlock(&f->state_lock);
    if (rc) return rc;
    result=vp_deliver(&f->state,&f->actor,29,token,&transport,f);
    pthread_mutex_lock(&f->state_lock);
    rc=vp_finish(&f->state,&f->actor,29,token,result);
    pthread_mutex_unlock(&f->state_lock);
    return rc;
}
static void normal_and_boundaries(void)
{
    struct fixture f; struct vp_snapshot snapshot;
    struct vp_status q,before; struct vp_state copy;
    struct vp_edge e={3,0,1,0}; vp_u64 token;
    unsigned i,j;
    init(&f);
    CHECK(!vp_readback(&f.state,&f.actor,&snapshot));
    CHECK(snapshot.generation==1 && !snapshot.event_serial && snapshot.count==6 && snapshot.active);
    for (j=0;j<6;j++) {
        CHECK(snapshot.keys[j].key_code==keys[j] && !snapshot.keys[j].status && snapshot.keys[j].from_type==1);
        q=request(keys[j]); CHECK(!sync_status(&f,&q));
        CHECK(q.phy.key_code==keys[j] && !q.phy.sub_key_code && !q.phy.status && !q.phy.ex_info && q.phy.from_type==1);
    }
    for (i=0;i<=25;i++) if (i!=24) {
        q=request(3); before=q;
        CHECK(vp_sync_reply(&f.state,&f.actor,f.state.qid,VP_GETTER_SOURCE,&q,i)==-EMSGSIZE);
        CHECK(!memcmp(&q,&before,24));
    }
    q=request(3); before=q;
    CHECK(vp_sync_reply(&f.state,&f.actor,f.state.qid,0,&q,24)==-EPERM);
    CHECK(!memcmp(&q,&before,24));
    CHECK(vp_sync_reply(&f.state,&f.actor,f.state.qid+1,VP_GETTER_SOURCE,&q,24)==-EPERM);
    CHECK(!memcmp(&q,&before,24));
    CHECK(vp_sync_reply(&f.state,&f.actor,f.state.qid,VP_GETTER_SOURCE,NULL,24)==-EMSGSIZE);
    q=request(1234); before=q;
    CHECK(vp_sync_reply(&f.state,&f.actor,f.state.qid,VP_GETTER_SOURCE,&q,24)==-ENOENT);
    before.phy.status=VP_STATUS_UNKNOWN; CHECK(!memcmp(&q,&before,24));
    q=request(3); q.opcode=1; before=q;
    CHECK(vp_sync_reply(&f.state,&f.actor,f.state.qid,VP_GETTER_SOURCE,&q,24)==-EOPNOTSUPP);
    before.phy.status=VP_STATUS_UNKNOWN; CHECK(!memcmp(&q,&before,24));
    CHECK(edge(&f,3,0)==-EALREADY && !f.sends);
    CHECK(edge(&f,111,1)==-ENOENT && !f.sends);
    CHECK(edge(&f,3,2)==-EOPNOTSUPP); CHECK(edge(&f,3,-1)==-EOPNOTSUPP);
    CHECK(edge(&f,3,(-2147483647-1))==-EOPNOTSUPP);
    e.sub_key_code=7; CHECK(vp_prepare(&f.state,&f.actor,29,&e,&token)==-EOPNOTSUPP);
    e.sub_key_code=0; e.ex_info=7; CHECK(vp_prepare(&f.state,&f.actor,29,&e,&token)==-EOPNOTSUPP);
    copy=f.state; CHECK(vp_prepare(&copy,&f.actor,29,&e,&token)==-EPERM);
    CHECK(vp_prepare(&f.state,&f.actor,30,&e,&token)==-EPERM);
    CHECK(vp_init(&f.state,f.state.qid)==-EBUSY); CHECK(vp_attach(&f.state,7)==-EBUSY);
    for (i=0;i<512;i++) for (j=0;j<6;j++) {
        vp_i32 level=(vp_i32)((i+1)%2); vp_u64 serial=i*6+j+1;
        CHECK(!edge(&f,keys[j],level)); CHECK(!vp_readback(&f.state,&f.actor,&snapshot));
        q=request(keys[j]); CHECK(!sync_status(&f,&q));
        CHECK(q.phy.status==level && snapshot.keys[j].status==level);
        CHECK(snapshot.generation==serial+1 && snapshot.event_serial==serial);
        CHECK(!memcmp(&f.last,&q.phy,16)); CHECK(edge(&f,keys[j],level)==-EALREADY && f.sends==serial);
    }
    CHECK(f.consumed==3072 && f.receiver_freed==3072 && !f.released);
    CHECK(f.state.status_unknown==3074 && f.state.status_rejected==28);
    done(&f);
}
static void unknown_quarantine(struct fixture *f)
{
    struct vp_status q=request(3),before=q;
    CHECK(vp_sync_reply(&f->state,&f->actor,f->state.qid,VP_GETTER_SOURCE,&q,24)==-EUCLEAN);
    before.phy.status=VP_STATUS_UNKNOWN; CHECK(!memcmp(&q,&before,24));
}
static void failures_and_tokens(void)
{
    struct fixture f; struct vp_snapshot out;
    struct vp_edge e={3,0,1,0}; struct vp_result result;
    vp_u64 first,second;
    init(&f); f.receiver_missing=1;
    CHECK(edge(&f,3,1)==-ENODEV && !f.allocated && !f.sends);
    CHECK(f.state.generation==1 && !f.state.keys[0].status);
    f.receiver_missing=0; f.alloc_fail=1;
    CHECK(edge(&f,3,1)==-ENOMEM);
    CHECK(!vp_readback(&f.state,&f.actor,&out) && out.generation==1 && !out.event_serial);
    f.alloc_fail=0; f.send_fail=1;
    CHECK(!vp_prepare(&f.state,&f.actor,29,&e,&first));
    CHECK(vp_prepare(&f.state,&f.actor,29,&e,&second)==-EBUSY);
    result=vp_deliver(&f.state,&f.actor,29,first,&transport,&f);
    CHECK(vp_finish(&f.state,&f.actor,29,first,result)==-EIO);
    CHECK(!vp_prepare(&f.state,&f.actor,29,&e,&second) && second>first);
    CHECK(vp_finish(&f.state,&f.actor,29,first,result)==-ESTALE);
    result=vp_deliver(&f.state,&f.actor,29,second,&transport,&f);
    CHECK(vp_finish(&f.state,&f.actor,29,second,result)==-EIO);
    CHECK(!vp_readback(&f.state,&f.actor,&out) && out.generation==1 && !out.event_serial && !out.pending);
    CHECK(!f.consumed && f.released==2);
    f.send_fail=0; CHECK(!edge(&f,3,1)); done(&f);
    init(&f); f.disappear_at=2;
    CHECK(edge(&f,3,1)==-ENODEV && !f.sends && f.released==1 && f.state.generation==1); done(&f);
    init(&f); f.disappear_at=3;
    CHECK(edge(&f,3,1)==-EUCLEAN && f.receiver_freed==1 && !f.released && f.state.generation==1);
    unknown_quarantine(&f); done(&f);
    init(&f); f.send_fail=1; f.free_fail=1;
    CHECK(edge(&f,3,1)==-EUCLEAN);
    CHECK(!vp_readback(&f.state,&f.actor,&out) && out.uncertain && out.retained && out.generation==1);
    CHECK(edge(&f,3,1)==-EUCLEAN); unknown_quarantine(&f); done(&f);
    init(&f); f.ambiguous=1;
    CHECK(edge(&f,3,1)==-EUCLEAN && f.receiver_freed==1 && !f.released);
    CHECK(!vp_readback(&f.state,&f.actor,&out) && out.uncertain && !out.retained && !out.event_serial);
    unknown_quarantine(&f); done(&f);
}
static void owner_and_processes(void)
{
    struct vp_state state={0}; struct vp_actor a=actor(),other;
    struct vp_status q,before; struct vp_snapshot out;
    struct vp_edge e={3,0,1,0}; vp_u64 token;
    struct fixture f; pid_t child; int status,first_fd,second_fd;
    unsigned i;
    const vp_u32 invalid[]={0,0x80ff0020u,0x80ff8001u,VP_GETTER_SOURCE,0x007a0040u};
    for (i=0;i<sizeof(invalid)/sizeof(*invalid);i++) CHECK(vp_init(&state,invalid[i])==-EINVAL);
    CHECK(!vp_init(&state,A7M5_INPUT_STATUS_QID)); CHECK(vp_open(&state,&a)==-ENODEV);
    CHECK(!vp_attach(&state,1)); CHECK(!vp_open(&state,&a));
    CHECK(vp_activate(&state,&a,29,1)==-ENODEV);
    CHECK(!vp_bind_reader(&state,&a)); CHECK(!vp_bind_reader(&state,&a));
    CHECK(vp_activate(&state,&a,0,1)==-EINVAL); CHECK(vp_activate(&state,&a,29,0)==-EINVAL);
    CHECK(!vp_activate(&state,&a,29,1));
    first_fd=open("/dev/null",O_RDWR|O_CLOEXEC); second_fd=open("/dev/null",O_RDWR|O_CLOEXEC);
    CHECK(first_fd>=0 && second_fd>=0 && first_fd!=second_fd);
    CHECK(vp_open(&state,&a)==-EBUSY); /* Second real host fd cannot claim the same core. */
    CHECK(!close(second_fd));
    CHECK(vp_activate(&state,&a,29,1)==-EBUSY);
    /* Actual inherited host fd is usable, but its owner identity cannot transfer across fork. */
    child=fork(); CHECK(child>=0);
    if (!child) {
        struct vp_actor b=actor(); struct vp_status r=request(3),old=r;
        int ok=fcntl(first_fd,F_GETFD)>=0 && vp_prepare(&state,&b,29,&e,&token)==-EPERM && vp_close(&state,&b)==-EPERM &&
            vp_readback(&state,&b,&out)==-EPERM &&
            vp_sync_reply(&state,&b,state.qid,VP_GETTER_SOURCE,&r,24)==-EPERM && !memcmp(&r,&old,24);
        _exit(ok ? 0:1);
    }
    CHECK(waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status));
    CHECK(!close(first_fd));
    other=a; other.tgid++; CHECK(vp_bind_reader(&state,&other)==-EPERM);
    other=a; other.mm++; CHECK(vp_prepare(&state,&other,29,&e,&token)==-EPERM);
    other=a; other.exec_id++; CHECK(vp_prepare(&state,&other,29,&e,&token)==-EPERM);
    q=request(3); before=q;
    CHECK(vp_sync_reply(&state,&other,state.qid,VP_GETTER_SOURCE,&q,24)==-EPERM);
    CHECK(!memcmp(&q,&before,24)); CHECK(state.last_status_tgid==other.tgid);
    CHECK(!vp_close(&state,&a)); CHECK(vp_open(&state,&other)==-EPERM); CHECK(!vp_open(&state,&a));
    CHECK(vp_activate(&state,&a,30,1)==-ESTALE); CHECK(!vp_activate(&state,&a,29,1));
    CHECK(!vp_prepare(&state,&a,29,&e,&token)); CHECK(vp_close(&state,&a)==-EBUSY);
    init(&f); CHECK(!edge(&f,3,1)); CHECK(!vp_close(&f.state,&f.actor));
    CHECK(f.state.keys[0].status==1 && !f.state.active); CHECK(!vp_open(&f.state,&f.actor));
    CHECK(!vp_activate(&f.state,&f.actor,29,1)); CHECK(edge(&f,3,1)==-EALREADY);
    CHECK(!edge(&f,3,0));
    f.state.event_serial=~(vp_u64)0; CHECK(vp_prepare(&f.state,&f.actor,29,&e,&token)==-EOVERFLOW);
    done(&f);
}
static void config_contract(void)
{
    unsigned char guarded[A7M5_INPUT_CONFIG_BYTES+2],other[A7M5_INPUT_CONFIG_BYTES];
    uint32_t words[A7M5_INPUT_CONFIG_BYTES/4]; unsigned i,j;
    memset(guarded,0x5a,sizeof(guarded));
    CHECK(a7m5_input_config_size(VP_PROFILE,A7M5_INPUT_CONFIG_ID)==A7M5_INPUT_CONFIG_BYTES);
    CHECK(a7m5_input_config_status_qid()==A7M5_INPUT_STATUS_QID);
    CHECK(a7m5_input_config_read(VP_PROFILE,A7M5_INPUT_CONFIG_ID,guarded+1)==A7M5_INPUT_CONFIG_BYTES);
    CHECK(guarded[0]==0x5a && guarded[sizeof(guarded)-1]==0x5a);
    CHECK(a7m5_input_config_copy(VP_PROFILE,A7M5_INPUT_CONFIG_ID,other,sizeof(other))==A7M5_INPUT_CONFIG_BYTES);
    CHECK(!memcmp(guarded+1,other,sizeof(other))); memcpy(words,other,sizeof(words));
    CHECK(words[0]==0 && words[1]==384 && words[2]==2 && words[3]==384);
    for (i=0;i<6;i++) for (j=0;j<12;j++) {
        uint32_t expected=j==2 ? keys[i] : j==9 ? A7M5_INPUT_STATUS_QID:0;
        CHECK(words[4+i*12+j]==expected);
    }
    for (i=6;i<8;i++) for (j=0;j<12;j++) {
        uint32_t expected=j==2 ? 0x0c000003u+i-6:j==8 ? 0x40u:0;
        CHECK(words[4+i*12+j]==expected);
    }
    for (i=100;i<104;i++) CHECK(words[i]==0);
    for (i=0;i<64;i++) {
        CHECK(a7m5_input_config_read(VP_PROFILE,A7M5_INPUT_CONFIG_ID,other)==A7M5_INPUT_CONFIG_BYTES);
        CHECK(!memcmp(other,guarded+1,sizeof(other)));
    }
    memset(other,0x77,sizeof(other));
    CHECK(a7m5_input_config_read(NULL,A7M5_INPUT_CONFIG_ID,other)==-ENOENT);
    CHECK(a7m5_input_config_read("factory",A7M5_INPUT_CONFIG_ID,other)==-ENOENT);
    CHECK(a7m5_input_config_read(VP_PROFILE,A7M5_INPUT_CONFIG_ID+1,other)==-ENOENT);
    CHECK(a7m5_input_config_read(VP_PROFILE,A7M5_INPUT_CONFIG_ID,NULL)==-EINVAL);
    CHECK(a7m5_input_config_copy(VP_PROFILE,A7M5_INPUT_CONFIG_ID,other,sizeof(other)-1)==-EMSGSIZE);
    for (i=0;i<sizeof(other);i++) CHECK(other[i]==0x77);
}
int main(int argc,char **argv)
{
    if (argc==3 && !strcmp(argv[1],"--dump")) {
        unsigned char bytes[A7M5_INPUT_CONFIG_BYTES]; FILE *file;
        assert(a7m5_input_config_read(VP_PROFILE,A7M5_INPUT_CONFIG_ID,bytes)==A7M5_INPUT_CONFIG_BYTES);
        file=fopen(argv[2],"wb"); assert(file);
        assert(fwrite(bytes,1,sizeof(bytes),file)==sizeof(bytes)); assert(!fclose(file));
        return 0;
    }
    assert(argc==1);
    static const vp_u32 queue_cases[][5]={
        {0,0,0,0,1},{0,1,0,0,1},{1,0,0,0,1},{0xffffffffu,0,0,0,1},
        {1,1,0,0,0},{0,2,0,0,0},{0,0xffffffffu,0,0,0},
        {0,1,1,0,0},{0,0,1,0,0},{0,1,0,1,0},{0,0,0,1,0}
    };
    for (unsigned i=0;i<sizeof(queue_cases)/sizeof(queue_cases[0]);i++) {
        const vp_u32 *q=queue_cases[i]; CHECK(vp_receiver_shape_valid(q[0],q[1],q[2],q[3])==(int)q[4]);
    }
    normal_and_boundaries(); failures_and_tokens(); owner_and_processes(); config_contract();
    printf("VIRTUAL_INPUT_HOST_PASS {\"assertions\":%u,\"normal_consumed\":3072,\"extra_consumed\":5,"
           "\"status_24B_freed\":%u,\"native_execution\":false}\n",checks,status_frees);
    return 0;
}
