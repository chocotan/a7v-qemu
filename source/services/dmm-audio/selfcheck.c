// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include "core.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <pthread.h>

static da_u64 fixture_base=0x280123000ULL; /* Host address label, never native physical evidence. */
static unsigned checks;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"check failed %s:%d: %s\n",__FILE__,__LINE__,#x); abort(); } __atomic_fetch_add(&checks,1,__ATOMIC_RELAXED); } while (0)
struct fixture {
    struct da_state state;
    struct da_actor actor;
    int fd, channel[2]; unsigned char *mirror;
    da_u32 reply_qid;
    void *maps[2],*request,*reply;
    unsigned maps_count,unmaps,allocations,sends,req_frees,reply_frees;
    int map_error,map_null,map_partial,map_alias,map_reentry,unmap_error,allocate_error,allocate_partial,send_error;
    int req_free_error,reply_free_error,queue_error,queue_busy,interrupt,alias;
    pthread_mutex_t mutex;
};
static void request(unsigned char *b)
{
    memset(b,0,40); b[0]=0x20; b[4]=0x3a; b[5]=6;
    memset(b+12,255,4); b[22]=1;
}
static int map(void *c,da_u64 physical,size_t bytes,void **out)
{
    struct fixture *f=c; unsigned slot=(unsigned)((physical-f->state.base)/DA_VIEW);
    CHECK(physical==f->state.base+(da_u64)slot*DA_VIEW && slot<2 && bytes==DA_VIEW);
    if (f->map_reentry) {
        struct da_lease ignored;
        CHECK(da_claim(&f->state,&f->actor,NULL,f,&ignored)==DA_BUSY);
    }
    if (f->map_alias) { *out=f->maps[0]; return 0; }
    if (f->map_null) return 0;
    if (f->map_error && !f->map_partial) return f->map_error;
    *out=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,f->fd,(off_t)(physical-f->state.base));
    CHECK(*out!=MAP_FAILED); f->maps[slot]=*out; f->maps_count++;
    return f->map_error;
}
static int unmap(void *c,void *p,size_t bytes)
{
    struct fixture *f=c; unsigned i;
    f->unmaps++; if (f->unmap_error) return f->unmap_error;
    CHECK(munmap(p,bytes)==0);
    for (i=0;i<2;i++) if (f->maps[i]==p) f->maps[i]=NULL;
    return 0;
}
static int queue(void *c,da_u32 qid,struct da_queue *q)
{ struct fixture *f=c; CHECK(qid==f->reply_qid); memset(q,0,sizeof(*q)); q->queued=f->queue_busy; return f->queue_error; }
static int allocate(void *c,da_u32 qid,void **out,unsigned bytes)
{
    struct fixture *f=c; CHECK(qid==f->reply_qid && bytes==40); f->allocations++;
    if (f->allocate_error && !f->allocate_partial) return f->allocate_error;
    *out=f->alias ? f->request : calloc(1,bytes); CHECK(*out!=NULL); f->reply=*out;
    return f->allocate_error;
}
static void source(void *c,void *body,da_u32 qid) { (void)c; CHECK(body && qid==DA_QID); }
static int send_message(void *c,da_u32 qid,void *body)
{
    struct fixture *f=c; CHECK(qid==f->reply_qid && body==f->reply); f->sends++;
    if (f->send_error) return f->send_error;
    CHECK(send(f->channel[0],body,40,MSG_NOSIGNAL)==40); return 0;
}
static int release_message(void *c,da_u32 qid,void *body)
{
    struct fixture *f=c;
    if (body==f->request) {
        CHECK(qid==DA_QID); f->req_frees++;
        if (f->req_free_error) return f->req_free_error;
        free(body); f->request=NULL; return 0;
    }
    CHECK(body==f->reply && qid==f->reply_qid); f->reply_frees++;
    if (f->reply_free_error) return f->reply_free_error;
    free(body); f->reply=NULL; return 0;
}
static int interrupted(void *c) { return ((struct fixture *)c)->interrupt; }
static const struct da_ops ops={map,unmap,queue,allocate,source,send_message,release_message,interrupted};
static int allocate_nested(void *c,da_u32 qid,void **out,unsigned bytes)
{
    struct fixture *f=c;
    CHECK(da_dispatch(&f->state,&f->actor,0,DA_QID,qid,f->request,40,&ops,f)==DA_BUSY);
    return allocate(c,qid,out,bytes);
}
static void init(struct fixture *f)
{
    memset(f,0,sizeof(*f)); f->actor=(struct da_actor){(da_u32)getpid(),1,111,222,3,0x111000,0x222000};
    f->reply_qid=0x81cf6147u;
    f->fd=memfd_create("owned-audio-ddr",MFD_CLOEXEC); CHECK(f->fd>=0);
    CHECK(ftruncate(f->fd,DA_RESERVED)==0);
    f->mirror=mmap(NULL,DA_RESERVED,PROT_READ|PROT_WRITE,MAP_SHARED,f->fd,0); CHECK(f->mirror!=MAP_FAILED);
    memset(f->mirror,0xa7,DA_RESERVED);
    CHECK(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,f->channel)==0);
    CHECK(pthread_mutex_init(&f->mutex,NULL)==0);
    CHECK(da_initialize(&f->state,19,DA_MODEL,0,fixture_base,DA_RESERVED,NULL,0)==0);
    CHECK(f->state.base==fixture_base && f->state.span_bytes==DA_RESERVED);
}
static void cleanup(struct fixture *f)
{
    unsigned i;
    if (f->reply==f->request) f->reply=NULL;
    free(f->request); free(f->reply);
    for (i=0;i<2;i++) if (f->maps[i]) CHECK(munmap(f->maps[i],DA_VIEW)==0);
    CHECK(munmap(f->mirror,DA_RESERVED)==0); CHECK(close(f->fd)==0);
    CHECK(close(f->channel[0])==0); CHECK(close(f->channel[1])==0);
    CHECK(pthread_mutex_destroy(&f->mutex)==0);
}
static int dispatch(struct fixture *f,const struct da_ops *operations)
{
    f->request=malloc(40); CHECK(f->request); request(f->request);
    return da_native_dispatch(&f->state,&f->actor,0,DA_QID,f->reply_qid,f->request,40,operations,f);
}
static da_u32 u32(const unsigned char *p)
{ return (da_u32)p[0]|((da_u32)p[1]<<8)|((da_u32)p[2]<<16)|((da_u32)p[3]<<24); }
static da_u64 u64(const unsigned char *p) { return (da_u64)u32(p)|((da_u64)u32(p+4)<<32); }
static void validation(void)
{
    struct da_state s={0}; struct da_span forbidden={fixture_base,4096}; unsigned char b[41],before[40]; unsigned i;
    da_u64 actual=77,reported=88;
    request(b); memcpy(before,b,40);
    CHECK(da_request_valid(DA_QID,0x81cf6147,0,b,40)==0);
    for (i=0;i<40;i++) { b[i]^=0x80; CHECK(da_request_valid(DA_QID,0x81cf6147,0,b,40)==DA_BAD); memcpy(b,before,40); }
    for (i=0;i<42;i++) if (i!=40) CHECK(da_request_valid(DA_QID,0x81cf6147,0,b,(int)i)==DA_BAD);
    CHECK(da_request_valid(DA_QID,0x81cf6147,1,b,40)==DA_BAD);
    CHECK(da_request_valid(0x0061003c,0x81cf6147,0,b,40)==DA_BAD);
    CHECK(da_request_valid(DA_QID,0x80306147,0,b,40)==DA_BAD);
    CHECK(da_request_valid(DA_QID,0x81cf7000,0,b,40)==DA_BAD);
    CHECK(da_request_valid(DA_QID,0x81cf6147,0,NULL,40)==DA_BAD);
    CHECK(DA_ROOT==0x222000000ULL && DA_ROOT_BYTES==0x10d00000ULL && DA_ABI==3);
    CHECK(da_initialize(&s,1,DA_MODEL,255,fixture_base,DA_RESERVED,NULL,0)==DA_BAD);
    CHECK(da_initialize(&s,1,"strict",0,fixture_base,DA_RESERVED,NULL,0)==DA_BAD);
    CHECK(da_initialize(&s,0,DA_MODEL,0,fixture_base,DA_RESERVED,NULL,0)==DA_BAD);
    CHECK(da_layout_valid(fixture_base,DA_RESERVED,&forbidden,1)==DA_BAD);
    forbidden=(struct da_span){~(da_u64)0,10}; CHECK(da_layout_valid(fixture_base,DA_RESERVED,&forbidden,1)==DA_BAD);
    forbidden=(struct da_span){fixture_base+DA_RESERVED,4096}; CHECK(da_layout_valid(fixture_base,DA_RESERVED,&forbidden,1)==0);
    forbidden=(struct da_span){0x214200000ULL,0x0f800000ULL};
    CHECK(da_layout_valid(fixture_base,DA_RESERVED,&forbidden,1)==0);
    CHECK(da_layout_valid(DA_ROOT,DA_RESERVED,&forbidden,1)==DA_BAD);
    CHECK(da_layout_valid(fixture_base+256,DA_RESERVED,NULL,0)==DA_BAD);
    CHECK(da_layout_valid(fixture_base,DA_ROOT_BYTES,NULL,0)==DA_BAD);
    CHECK(da_layout_valid(DA_DDR_BEGIN,DA_RESERVED,NULL,0)==0);
    CHECK(da_layout_valid(DA_DDR_END-DA_RESERVED,DA_RESERVED,NULL,0)==0);
    CHECK(da_layout_valid(DA_DDR_BEGIN-4096,DA_RESERVED,NULL,0)==DA_BAD);
    CHECK(da_layout_valid(DA_DDR_END-DA_RESERVED+4096,DA_RESERVED,NULL,0)==DA_BAD);
    CHECK(da_layout_valid(~(da_u64)0-4095,DA_RESERVED,NULL,0)==DA_BAD);
    CHECK(da_layout_valid(fixture_base,DA_RESERVED,NULL,1)==DA_BAD);
    CHECK(da_layout_valid(DA_ROOT,DA_RESERVED,NULL,0)==0); /* No inferred original pool exclusion. */
    CHECK(da_initialize(&s,1,DA_MODEL,0,DA_DDR_END,DA_RESERVED,NULL,0)==DA_BAD && !s.initialized);
    CHECK(da_pcm_footprint(0x70,&actual,&reported)==0 && actual==0x400 && reported==0x300);
    CHECK(da_pcm_footprint(1,&actual,&reported)==DA_BAD);
    CHECK(da_pcm_footprint(~(da_u64)1,&actual,&reported)==DA_BAD);
    CHECK(da_audio_span_valid(0x10000,DA_BYTES,0x70)==DA_BAD);
    CHECK(da_audio_span_valid(DA_BYTES,DA_BYTES,0x100070)==DA_BAD);
    CHECK(da_audio_span_valid(DA_BYTES+DA_EXTRA,DA_BYTES,0x100070)==0);
    CHECK(da_audio_span_valid(DA_VIEW,DA_BYTES-1,0x70)==DA_BAD);
    CHECK(da_audio_span_valid(DA_VIEW,DA_BYTES,1)==DA_BAD);
    for (i=0;i<4096;i+=2) {
        CHECK(da_pcm_footprint(i,&actual,&reported)==0);
        CHECK(actual>=2*i && (actual==reported || actual==reported+256));
    }
}
static void backing(void)
{
    struct fixture f; struct da_lease a,b,stale; void *view; struct da_actor bad;
    unsigned char *pattern=malloc(DA_BYTES+DA_EXTRA),*readback=malloc(DA_BYTES+DA_EXTRA);
    unsigned i; pid_t pid; int status;
    CHECK(pattern && readback); init(&f);
    CHECK(da_claim(&f.state,&f.actor,&ops,&f,&a)==0);
    CHECK(a.bytes==DA_VIEW && a.physical==f.state.base && a.handle==0x8400 && a.serial==1);
    CHECK(da_claim(&f.state,&f.actor,&ops,&f,&b)==0 && b.physical==f.state.base+DA_VIEW && b.handle==0x8401);
    CHECK(da_claim(&f.state,&f.actor,&ops,&f,&stale)==DA_BUSY);
    CHECK(a.physical+DA_VIEW==b.physical && DA_BYTES+DA_EXTRA<=DA_VIEW);
    for (i=0;i<DA_VIEW;i++) CHECK(f.mirror[i]==0 && f.mirror[DA_VIEW+i]==0);
    for (i=0;i<DA_BYTES+DA_EXTRA;i++) pattern[i]=(unsigned char)(i*29u+(i>>9)+3);
    CHECK(da_write(&f.state,&f.actor,&a,0,pattern,DA_BYTES+DA_EXTRA)==0);
    CHECK(!memcmp(f.mirror,pattern,DA_BYTES+DA_EXTRA));
    CHECK(da_read(&f.state,&f.actor,&a,0,readback,DA_BYTES+DA_EXTRA)==0);
    CHECK(!memcmp(readback,pattern,DA_BYTES+DA_EXTRA));
    f.mirror[DA_BYTES+DA_EXTRA-1]^=0x5a;
    CHECK(da_read(&f.state,&f.actor,&a,DA_BYTES+DA_EXTRA-1,readback,1)==0);
    CHECK(readback[0]==(unsigned char)(pattern[DA_BYTES+DA_EXTRA-1]^0x5a));
    CHECK(da_resolve(&f.state,&f.actor,&a,DA_VIEW,1,&view)==DA_BAD);
    CHECK(da_resolve(&f.state,&f.actor,&a,~(da_u64)0,1,&view)==DA_BAD);
    CHECK(da_resolve(&f.state,&f.actor,&a,1,(size_t)-1,&view)==DA_BAD);
    CHECK(da_resolve(&f.state,&f.actor,&a,0,DA_VIEW,&view)==0);
    CHECK(da_write(&f.state,&f.actor,&a,1,view,32)==DA_BAD);
    for (i=0;i<7;i++) {
        bad=f.actor;
        switch (i) {
        case 0:bad.mm_cookie++;break;
        case 1:bad.tgid++;break;
        case 2:bad.start_time++;break;
        case 3:bad.start_boottime++;break;
        case 4:bad.self_exec_id++;break;
        case 5:bad.leader_cookie++;break;
        case 6:bad.is_im=0;break;
        }
        CHECK(da_read(&f.state,&bad,&a,0,readback,1)==DA_BAD);
    }
    stale=a; stale.instance++; CHECK(da_read(&f.state,&f.actor,&stale,0,readback,1)==DA_BAD);
    stale=a; stale.serial++; CHECK(da_read(&f.state,&f.actor,&stale,0,readback,1)==DA_BAD);
    pid=fork(); CHECK(pid>=0);
    if (!pid) { bad=f.actor; bad.tgid=(da_u32)getpid(); _exit(da_read(&f.state,&bad,&a,0,readback,1)==DA_BAD ? 0 : 1); }
    CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0);
    CHECK(da_release_unpublished(&f.state,&f.actor,&a,&ops,&f)==0);
    CHECK(da_read(&f.state,&f.actor,&a,0,readback,1)==DA_BAD);
    CHECK(da_claim(&f.state,&f.actor,&ops,&f,&stale)==0 && stale.handle==0x8800);
    CHECK(da_release_unpublished(&f.state,&f.actor,&a,&ops,&f)==DA_BUSY);
    CHECK(da_release_unpublished(&f.state,&f.actor,&stale,&ops,&f)==0);
    CHECK(da_release_unpublished(&f.state,&f.actor,&b,&ops,&f)==0);
    cleanup(&f); free(pattern); free(readback);
}
static void success(void)
{
    struct fixture f; unsigned char body[40]; unsigned i;
    init(&f); CHECK(dispatch(&f,&ops)==0);
    CHECK(recv(f.channel[1],body,40,0)==40);
    CHECK(body[0]==0x20 && body[1]==0x80 && u32(body+12)==0x8400 && u32(body+16)==DA_UNIT);
    CHECK(body[8]==1 && u64(body+24)==f.state.base && u32(body+32)==DA_BYTES);
    for (i=0;i<40;i++) if (!(i==0 || i==1 || i==8 || (i>=12 && i<20) || (i>=24 && i<36))) CHECK(body[i]==0);
    CHECK(f.state.last.request_owner==DA_FREED && f.state.last.reply_owner==DA_QUEUE && f.state.last.published);
    CHECK(f.req_frees==1 && f.reply_frees==0 && f.state.replies==1);
    free(f.reply); f.reply=NULL;
    CHECK(da_release_unpublished(&f.state,&f.actor,&f.state.last.lease,&ops,&f)==DA_BUSY);
    cleanup(&f);
}
static void failures(void)
{
    struct fixture f; unsigned i; struct da_ops nested_ops=ops;
    for (i=0;i<13;i++) {
        init(&f);
        switch (i) {
        case 0:f.map_error=-41;break;
        case 1:f.map_null=1;break;
        case 2:f.map_error=-42;f.map_partial=1;break;
        case 3:f.allocate_error=-43;break;
        case 4:f.allocate_error=-44;f.allocate_partial=1;break;
        case 5:f.send_error=-45;break;
        case 6:f.send_error=-46;f.reply_free_error=-47;break;
        case 7:f.req_free_error=-48;break;
        case 8:f.interrupt=1;break;
        case 9:f.queue_error=-49;break;
        case 10:f.queue_busy=1;break;
        case 11:f.allocate_error=-50;f.unmap_error=-51;break;
        case 12:f.alias=1;break;
        }
        CHECK(dispatch(&f,&ops)!=0 && f.state.stopped);
        CHECK(f.state.first_failure.sequence && f.state.last.error);
        if (i==7) {
            CHECK(f.state.last.published && f.state.last.reply_owner==DA_QUEUE && f.state.last.request_owner==DA_PROVIDER);
            CHECK(f.state.slot[0].active && f.state.slot[0].published && f.unmaps==0);
        } else {
            CHECK(!f.state.last.published && f.state.last.request_owner==DA_CALLER && f.req_frees==0);
            if (i==6 || i==11 || i==12) CHECK(f.state.slot[0].active);
            else CHECK(!f.state.slot[0].active);
        }
        cleanup(&f);
    }
    init(&f); nested_ops.allocate=allocate_nested;
    CHECK(dispatch(&f,&nested_ops)==DA_STOPPED && f.sends==0 && f.state.stopped);
    CHECK(f.reply_frees==1 && f.unmaps==1); cleanup(&f);
}
struct concurrent { struct fixture *f; struct da_lease lease; int rc; };
static void *claim_thread(void *arg)
{
    struct concurrent *a=arg;
    CHECK(pthread_mutex_lock(&a->f->mutex)==0);
    a->rc=da_claim(&a->f->state,&a->f->actor,&ops,a->f,&a->lease);
    CHECK(pthread_mutex_unlock(&a->f->mutex)==0); return NULL;
}
static void lifecycle(void)
{
    struct fixture f; struct concurrent args[8]; pthread_t threads[8]; unsigned i,ok=0;
    struct da_lease lease,first; unsigned char body[40];
    init(&f);
    CHECK(da_claim(&f.state,&f.actor,&ops,&f,&lease)==0);
    f.mirror[0]=0x7e; f.map_alias=1;
    CHECK(da_claim(&f.state,&f.actor,&ops,&f,&first)==DA_STOPPED);
    CHECK(f.state.stopped && f.unmaps==0 && f.mirror[0]==0x7e);
    CHECK(f.state.slot[0].active && f.state.slot[1].active);
    cleanup(&f);
    init(&f); f.map_reentry=1;
    CHECK(da_claim(&f.state,&f.actor,&ops,&f,&lease)==DA_STOPPED);
    CHECK(f.state.stopped && !f.state.slot[0].active && f.unmaps==1);
    cleanup(&f);
    init(&f);
    for (i=0;i<8;i++) { args[i].f=&f; CHECK(pthread_create(&threads[i],NULL,claim_thread,&args[i])==0); }
    for (i=0;i<8;i++) { CHECK(pthread_join(threads[i],NULL)==0); if (!args[i].rc) ok++; else CHECK(args[i].rc==DA_BUSY); }
    CHECK(ok==2 && f.maps_count==2);
    for (i=0;i<8;i++) if (!args[i].rc) CHECK(da_release_unpublished(&f.state,&f.actor,&args[i].lease,&ops,&f)==0);
    for (i=0;i<30;i++) {
        CHECK(da_claim(&f.state,&f.actor,&ops,&f,&lease)==0);
        if (!i) first=lease;
        CHECK(da_release_unpublished(&f.state,&f.actor,&lease,&ops,&f)==0);
    }
    /* No 5bit generation ABA: exhausted slots are retired rather than wrapped. */
    CHECK(f.state.slot[0].generation==31);
    for (i=0;i<30;i++) {
        CHECK(da_claim(&f.state,&f.actor,&ops,&f,&lease)==0);
        CHECK(da_release_unpublished(&f.state,&f.actor,&lease,&ops,&f)==0);
    }
    CHECK(da_claim(&f.state,&f.actor,&ops,&f,&lease)==DA_BUSY);
    CHECK(da_release_unpublished(&f.state,&f.actor,&first,&ops,&f)==DA_BUSY);
    cleanup(&f);
    for (i=0x21;i<=0x22;i++) {
        init(&f); request(body); body[0]=(unsigned char)i;
        CHECK(da_dispatch(&f.state,&f.actor,0,DA_QID,0x81cf6147,body,40,&ops,&f)==DA_BAD);
        CHECK(f.state.stopped && !f.req_frees && !f.maps_count && f.state.last.request_owner==DA_CALLER);
        cleanup(&f);
    }
    init(&f); request(body);
    CHECK(da_dispatch(&f.state,&f.actor,0,0x9004015e,0x81cf6147,body,40,&ops,&f)==DA_BAD);
    CHECK(!f.state.stopped && !f.req_frees && !f.maps_count); cleanup(&f);
}
static void query_body(unsigned char *body,da_u32 handle)
{
    unsigned i; memset(body,0,40); body[0]=0x2a;
    for (i=0;i<4;i++) body[8+i]=(unsigned char)(handle>>(8*i));
}
static void drain(struct fixture *f,unsigned char *body)
{
    CHECK(recv(f->channel[1],body,40,0)==40); free(f->reply); f->reply=NULL;
}
static void queries(void)
{
    struct fixture f; unsigned char body[40],copy[40]; struct da_lease lease; unsigned n;
    init(&f); CHECK(dispatch(&f,&ops)==0); drain(&f,body); lease=f.state.last.lease;
    f.mirror[DA_BYTES]=0x6b;
    for (n=0;n<3;n++) {
        f.reply_qid=n==2 ? 0x82826fffu : 0x82826000u+n;
        f.request=malloc(40); CHECK(f.request); query_body(f.request,lease.handle);
        CHECK(da_request_valid(DA_QID,0x81cf6147,0,f.request,40)==DA_BAD);
        CHECK(da_native_dispatch(&f.state,&f.actor,0,DA_QID,f.reply_qid,f.request,40,&ops,&f)==0);
        drain(&f,body);
        CHECK(body[0]==0x2a && body[1]==0x80 && body[8]==1 && u32(body+12)==lease.handle);
        CHECK(u32(body+16)==DA_UNIT && u64(body+24)==lease.physical && u32(body+32)==DA_BYTES);
        CHECK(f.maps_count==1 && !f.unmaps && f.mirror[DA_BYTES]==0x6b);
        CHECK(f.state.last.map_rc==DA_NOT_CALLED && f.state.last.request_owner==DA_FREED);
        CHECK(f.state.slot[0].published && f.state.slot[0].lease.serial==lease.serial);
    }
    f.reply_qid=0x81cf6147; CHECK(dispatch(&f,&ops)==0); drain(&f,body);
    CHECK(f.state.last.lease.handle==0x8401 && f.state.last.lease.physical==f.state.base+DA_VIEW);
    f.reply_qid=0x82826123; f.request=malloc(40); CHECK(f.request);
    query_body(f.request,f.state.last.lease.handle);
    CHECK(da_native_dispatch(&f.state,&f.actor,0,DA_QID,f.reply_qid,f.request,40,&ops,&f)==0);
    drain(&f,body); CHECK(u32(body+12)==0x8401 && u64(body+24)==f.state.base+DA_VIEW);
    cleanup(&f);
    for (n=0;n<13;n++) {
        da_u32 handle; int rc;
        init(&f); CHECK(dispatch(&f,&ops)==0); drain(&f,body); lease=f.state.last.lease; handle=lease.handle;
        f.mirror[0]=0xa3; f.reply_qid=0x82826a57;
        if (n==0) handle^=0xc00;
        if (n==1) handle=0x8401;
        if (n==12) { struct da_lease unpublished; CHECK(!da_claim(&f.state,&f.actor,&ops,&f,&unpublished)); handle=unpublished.handle; }
        f.request=malloc(40); CHECK(f.request); query_body(f.request,handle);
        switch (n) {
        case 2:f.reply_qid=0x81cf6147;break;
        case 3:((unsigned char *)f.request)[39]=1;break;
        case 4:((unsigned char *)f.request)[4]=1;break;
        case 5:((unsigned char *)f.request)[22]=1;break;
        case 6:((unsigned char *)f.request)[12]=255;break;
        case 7:f.actor.self_exec_id++;break;
        case 8:f.send_error=-61;break;
        case 9:f.allocate_error=-62;break;
        case 10:f.req_free_error=-63;break;
        case 11:f.send_error=-64;f.reply_free_error=-65;break;
        }
        memcpy(copy,f.request,40);
        rc=da_native_dispatch(&f.state,&f.actor,0,DA_QID,f.reply_qid,f.request,40,&ops,&f);
        CHECK(rc && f.state.stopped && f.state.slot[0].active && f.state.slot[0].published);
        CHECK(!memcmp(&lease,&f.state.slot[0].lease,sizeof(lease)) && !f.unmaps && f.mirror[0]==0xa3);
        if (n==10) CHECK(f.state.last.published && f.state.last.request_owner==DA_PROVIDER);
        else CHECK(!f.state.last.published && f.state.last.request_owner==DA_CALLER && !memcmp(copy,f.request,40));
        cleanup(&f);
    }
}
static void unavailable_unit_query(unsigned opcode)
{
    struct fixture f;unsigned char received[40];
    init(&f);
    f.request=calloc(1,40);CHECK(f.request);
    ((unsigned char *)f.request)[0]=(unsigned char)opcode;
    if (opcode==0x18) {
        ((unsigned char *)f.request)[4]=0x58;((unsigned char *)f.request)[5]=0x0b;((unsigned char *)f.request)[6]=5;
    } else {
        ((unsigned char *)f.request)[4]=0x2a;((unsigned char *)f.request)[5]=6;
        memset((unsigned char *)f.request+12,0xff,4);((unsigned char *)f.request)[22]=1;
    }
    CHECK(!da_native_dispatch(&f.state,&f.actor,0,DA_QID,f.reply_qid,f.request,40,&ops,&f));
    CHECK(recv(f.channel[1],received,40,0)==40);
    CHECK(received[0]==opcode && received[1]==0x80 && received[2]==0 && received[3]==0xfc);
    CHECK(!u32(received+16) && !f.state.stopped && !f.state.serial && !f.maps_count);
    CHECK(!f.state.slot[0].active && !f.state.slot[0].published && !f.state.slot[1].published);
    CHECK(f.state.last.request_owner==DA_FREED && f.state.last.published);
    free(f.reply);f.reply=NULL;
    CHECK(!dispatch(&f,&ops) && !f.state.stopped && f.state.slot[0].published);
    cleanup(&f);
}

int main(void)
{
    unavailable_unit_query(0x18); unavailable_unit_query(0x20);
    static const da_u64 bases[]={DA_DDR_BEGIN,0x280123000ULL,DA_DDR_END-DA_RESERVED};
    validation(); failures(); lifecycle();
    for (unsigned i=0;i<sizeof(bases)/sizeof(bases[0]);i++) {
        fixture_base=bases[i]; backing(); success(); queries();
    }
    printf("DMM_AUDIO_HOST_PASS {\"checks\":%u,\"full_readback_bytes\":%u,\"memfd_shared_views\":true,"
           "\"socket_reply_consumed\":true,\"native_allocation_query_implemented\":true,\"dma_verified\":false,\"vm_started\":false}\n",checks,DA_BYTES+DA_EXTRA);
    return 0;
}
