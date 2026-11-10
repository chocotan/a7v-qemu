/* SPDX-License-Identifier: GPL-2.0-only */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdatomic.h>
#include "core.h"
#include "../../source/services/display-control/core.h"
#include "../../source/services/stream2/table_lease_core.h"
#include "../../source/services/dmm-audio/core.h"

static da_u64 audio_fixture_base=0x2c0123000ULL; /* Host label; never native physical evidence. */
static _Atomic unsigned checks;
#define CHECK(x) do { checks++; if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); abort(); } } while (0)
struct packet { void *allocation,*body; cp_u32 qid; unsigned bytes,alive,queued; };
struct fixture {
    int fd; unsigned char *view,*alias; cp_u64 offset;
    struct cp_resource lease; struct cp_state state; struct cp_actor actor;
    struct s2_cap_state resource_state; struct s2_cap_lease resource_lease;
    unsigned resource_pins;
    struct packet packets[128]; unsigned packet_count;
    void *enqueued,*cold_enqueued;
    unsigned cold_allocations;
    int cold_fail_alloc_at,cold_fail_send,cold_metadata_fault,cold_fail_cleanup;
    unsigned reads,writes,queue_checks,allocations,sends,frees,receiver_frees,publishes;
    int fail_read,corrupt_read,fail_write,fail_allocate,null_allocate,fail_send;
    int bad_queue,bad_queue_field,fail_publish,fail_request_free,fail_reply_free,reenter;
    int reenter_before,corrupt_control;
    void *nested_request;
    struct da_state audio_state;
    int audio_fd,audio_identity_fault,audio_unmap_error;
    unsigned char *audio_view,*audio_alias;
    unsigned audio_maps,audio_unmaps,audio_identity_calls;
    const struct da_guard *audio_guard;
    struct dc_state display_state;
    pthread_mutex_t display_lock;
    unsigned display_calls,display_sync_calls;
    int display_reenter,display_fault;
    void *display_nested;
};
static cp_u32 word(const void *p) { cp_u32 v; memcpy(&v,p,4); return v; }
/* Imaging records the whole body when the reported size fits the 40B record buffer. */
static unsigned imaging_raw_expect(const void *body)
{ cp_u32 hdr=word((const unsigned char *)body-8); return (hdr>0 && hdr<=40)?hdr:8u; }
static void p32(void *p,cp_u32 v) { memcpy(p,&v,4); }
static void p64(void *p,cp_u64 v) { memcpy(p,&v,8); }
static struct packet *packet(struct fixture *f,void *body)
{
    unsigned n; for (n=0;n<f->packet_count;n++) if (f->packets[n].body==body && f->packets[n].alive) return &f->packets[n];
    CHECK(0); return NULL;
}
static void *message(struct fixture *f,cp_u32 qid,unsigned bytes,cp_u32 src)
{
    struct packet *p;
    CHECK(f->packet_count<sizeof(f->packets)/sizeof(f->packets[0]));
    p=&f->packets[f->packet_count++];
    /* +40 slack so a deliberately forged size header stays inside the allocation. The kernel
     * path trusts the native transport's own size, which never exceeds its allocation. */
    p->allocation=calloc(1,64+bytes+40); CHECK(p->allocation!=NULL);
    p->body=(unsigned char *)p->allocation+64; p->qid=qid; p->bytes=bytes; p->alive=1;
    /* Host OSAL pool model: genuine owned allocation, original 24B metadata and 40B prefix. */
    p32((unsigned char *)p->body-12,src); p32((unsigned char *)p->body-8,bytes);
    ((unsigned char *)p->body)[-14]=1; ((unsigned char *)p->body)[-15]=0x41;
    return p->body;
}
static int mem_read(void *c,cp_u64 off,void *out,size_t bytes)
{
    struct fixture *f=c; f->reads++;
    CHECK(off<=CP_TABLE_BYTES && bytes<=CP_TABLE_BYTES-off);
    if ((int)f->reads==f->fail_read) return -71;
    CHECK(!s2_cap_read(&f->resource_state,&f->resource_lease,off,out,bytes));
    if ((int)f->reads==f->corrupt_read && bytes) ((unsigned char *)out)[0]^=1;
    return 0;
}
static int mem_write(void *c,cp_u64 off,const void *in,size_t bytes)
{
    struct fixture *f=c; f->writes++;
    CHECK(off<=CP_TABLE_BYTES && bytes<=CP_TABLE_BYTES-off);
    if ((int)f->writes==f->fail_write) return -72;
    CHECK(!s2_cap_write(&f->resource_state,&f->resource_lease,off,in,bytes));
    CHECK(!memcmp(f->alias+f->offset+off,in,bytes));
    return 0;
}
static int publish(void *c)
{
    struct fixture *f=c; f->publishes++;
    CHECK(f->state.phase==CP_BOUND);
    return f->fail_publish ? -73 : s2_cap_publish(&f->resource_state,&f->resource_lease);
}
static const struct cp_ops ops;
static int queue(void *c,cp_u32 qid,struct cp_queue *q)
{
    struct fixture *f=c; f->queue_checks++;
    CHECK((qid>=0x80306000u && qid<=0x80306fffu) || qid==CP_SYNC_SOURCE || qid==CP_IMAGING_SOURCE ||
          (qid>=0x81cf6000u && qid<=0x81cf6fffu) || (qid>=0x82826000u && qid<=0x82826fffu));
    CHECK(f->enqueued==NULL); memset(q,0,sizeof(*q));
    if (f->reenter_before && f->queue_checks==1) {
        f->nested_request=message(f,CP_HDMI_QID,12,0x81cf6012);
        CHECK(cp_dispatch(&f->state,&f->actor,0,CP_HDMI_QID,0x81cf6012,f->nested_request,12,&ops,c)==CP_BUSY);
    }
    if (f->queue_checks==2) {
        if (f->corrupt_control==1) f->state.hdmi.parameter.premium_selector^=1;
        if (f->corrupt_control==2) f->state.hdmi.wrapper.parameter=(void *)1;
    }
    if ((int)f->queue_checks==f->bad_queue) {
        switch (f->bad_queue_field) {
        case 0:q->async_callbacks=1;break; case 1:q->broadcast=1;break;
        case 2:q->sync_callback=1;break; case 4:q->async_callbacks=2;break; default:q->queued=1;break;
        }
    }
    return 0;
}
static int allocate(void *c,cp_u32 qid,void **out,unsigned bytes)
{
    struct fixture *f=c; f->allocations++;
    CHECK(bytes==8 || bytes==12 || bytes==16 || bytes==18 || bytes==24 || bytes==36 || bytes==40 ||
          (qid>=0x81cf6000u && qid<=0x81cf6fffu && bytes>=12 && bytes<=400));
    if (f->fail_allocate) return -74;
    *out=f->null_allocate ? NULL : message(f,qid,bytes,0);
    return 0;
}
static void set_source(void *c,void *body,cp_u32 src)
{
    struct fixture *f=c; packet(f,body); p32((unsigned char *)body-12,src);
}
static const struct cp_ops ops;
static int enqueue(void *c,cp_u32 qid,void *body)
{
    struct fixture *f=c; struct packet *p=packet(f,body);
    f->sends++; CHECK(p->qid==qid && !p->queued && f->enqueued==NULL);
    if (f->fail_send) return -75;
    p->queued=1; f->enqueued=body;
    if (f->reenter) {
        f->nested_request=message(f,CP_QID,24,0x80306abc);
        p32((unsigned char *)f->nested_request+4,0x1000);
        CHECK(cp_dispatch(&f->state,&f->actor,0,CP_QID,0x80306abc,f->nested_request,24,&ops,c)==CP_BUSY);
    }
    return 0;
}
static int release(void *c,cp_u32 qid,void *body)
{
    struct fixture *f=c; struct packet *p=packet(f,body);
    CHECK(p->qid==qid && ((unsigned char *)body)[-14]==1);
    if ((qid>>28)==9 && f->fail_request_free) return -76;
    if ((qid>>28)==8 && f->fail_reply_free) return -77;
    CHECK(!p->queued);
    ((unsigned char *)body)[-14]=0; memset(body,0xdd,p->bytes);
    free(p->allocation); p->alive=0; p->allocation=NULL; f->frees++;
    return 0;
}
static int context_interrupted(void *c) { struct fixture *f=c; return f->state.quarantined; }
static int audio_map(void *context,da_u64 physical,size_t bytes,void **out)
{
    struct fixture *f=context; da_u64 base=f->audio_state.base;
    CHECK(f->audio_view && bytes==DA_VIEW && physical>=base &&
        physical-base<=f->audio_state.span_bytes-DA_VIEW && !((physical-base)%DA_VIEW));
    *out=f->audio_view+(physical-base); f->audio_maps++; return 0;
}
static int audio_unmap(void *context,void *view,size_t bytes)
{
    struct fixture *f=context; CHECK(bytes==DA_VIEW && (view==f->audio_view || view==f->audio_view+DA_VIEW));
    f->audio_unmaps++; return f->audio_unmap_error;
}
static int audio_queue(void *context,da_u32 qid,struct da_queue *out)
{
    struct cp_queue q; int rc=queue(context,qid,&q);
    out->queued=q.queued; out->async_callbacks=q.async_callbacks; out->broadcast=q.broadcast;
    out->sync_callback=q.sync_callback; return rc;
}
static int audio_interrupted(void *context)
{
    struct fixture *f=context;
    return f->audio_guard && f->audio_guard->interrupted(f->audio_guard->context);
}
static const struct da_ops audio_ops={audio_map,audio_unmap,audio_queue,allocate,set_source,enqueue,release,audio_interrupted};
static int audio_identity(void *context,struct da_identity *id)
{
    struct fixture *f=context; f->audio_identity_calls++; memset(id,0,sizeof(*id));
    if (!f->audio_state.initialized || f->audio_state.stopped || f->audio_identity_fault==10) return DA_STOPPED;
    id->abi=DA_ABI; id->size=sizeof(*id); id->instance=f->audio_state.instance;
    id->physical=f->audio_state.base; id->span_bytes=f->audio_state.span_bytes; id->wire_bytes=DA_BYTES;
    id->owned_bytes=DA_VIEW; id->slots=DA_SLOTS; id->flags=DA_ID_READY; memcpy(id->model,DA_MODEL,sizeof(DA_MODEL));
    switch (f->audio_identity_fault) {
    case 1:id->abi=2;break; case 2:id->instance=0;break; case 3:id->physical++;break;
    case 4:id->span_bytes++;break; case 5:id->wire_bytes++;break; case 6:id->owned_bytes++;break;
    case 7:id->slots++;break; case 8:id->flags=0;break; case 9:id->model[0]^=1;break;
    case 11:id->instance++;break;
    case 12:id->physical=DA_DDR_BEGIN-DA_PAGE_BYTES;break;
    case 13:id->physical=DA_DDR_END-DA_RESERVED+DA_PAGE_BYTES;break;
    case 14:id->physical=~(da_u64)0-DA_PAGE_BYTES+1;break;
    case 15:id->flags=(DA_ID_READY&~DA_ID_OWNED_PAGES)|1u;break;
    case 16:id->size--;break;
    case 17:id->flags|=1u;break;
    case 18:id->physical=DA_DDR_BEGIN;break; /* Valid address changed since bind. */
    }
    return 0;
}
static int audio_transport(void *context,const struct da_actor *actor,int sync,da_u32 qid,da_u32 src,
                            void *body,int bytes,struct da_record *out,const struct da_guard *guard)
{
    struct fixture *f=context; int rc;
    CHECK(!f->audio_guard && guard && guard->interrupted);
    f->audio_guard=guard;
    rc=da_native_dispatch(&f->audio_state,actor,sync,qid,src,body,bytes,&audio_ops,f);
    *out=f->audio_state.last; f->audio_guard=NULL; return rc;
}
static _Thread_local struct fixture *display_fixture,*display_active;
static int display_export(void *context,cp_u32 qid,void *body);
static int display_sync_export(void *context,cp_u32 qid,void *body);
static const struct cp_ops ops={.read=mem_read,.write=mem_write,.publish=publish,.queue=queue,
    .allocate=allocate,.source=set_source,.send=enqueue,.release=release,.interrupted=context_interrupted,
    .dmm_identity=audio_identity,.dmm_transport=audio_transport,
    .display_send=display_export,.display_sync_send=display_sync_export};
static int lease_get(void *c) { struct fixture *f=c; CHECK(!f->resource_pins); f->resource_pins++; return 0; }
static void lease_put(void *c) { struct fixture *f=c; CHECK(f->resource_pins==1); f->resource_pins--; }
static int lease_map(void *c,u64 physical,void **out)
{
    struct fixture *f=c; CHECK(physical==CP_PHYSICAL+f->offset);
    *out=f->view+f->offset; return 0;
}
static void lease_unmap(void *c,void *view) { struct fixture *f=c; CHECK(view==f->view+f->offset); }
static struct s2_cap_ops resource_ops(struct fixture *f)
{
    return (struct s2_cap_ops){.context=f,.get=lease_get,.put=lease_put,.map=lease_map,.unmap=lease_unmap};
}
static void init(struct fixture *f)
{
    memset(f,0,sizeof(*f)); CHECK(!pthread_mutex_init(&f->display_lock,NULL));
    f->offset=0x7000; /* Host fixture only, never a guest default. */
    f->fd=memfd_create("capid-real-shared",MFD_CLOEXEC); CHECK(f->fd>=0);
    CHECK(!ftruncate(f->fd,CP_SPAN));
    f->view=mmap(NULL,CP_SPAN,PROT_READ|PROT_WRITE,MAP_SHARED,f->fd,0);
    f->alias=mmap(NULL,CP_SPAN,PROT_READ|PROT_WRITE,MAP_SHARED,f->fd,0);
    CHECK(f->view!=MAP_FAILED && f->alias!=MAP_FAILED && f->view!=f->alias);
    memset(f->view+f->offset,0xa7,CP_TABLE_BYTES);
    {
        struct s2_config config={.backing={{0x2f2000000ULL,0x1000},{0x2f2010000ULL,0x4000},
                                           {CP_PHYSICAL,CP_SPAN}},.logical_alias=CP_LOGICAL,.logical_size=CP_SPAN};
        struct s2_cap_ops backend=resource_ops(f);
        CHECK(!s2_cap_start(&f->resource_state,&config));
        CHECK(!s2_cap_claim(&f->resource_state,&backend,f->offset,&f->resource_lease));
    }
    f->lease=(struct cp_resource){f->resource_lease.generation,f->resource_lease.logical,
                                  f->resource_lease.physical,f->resource_lease.bytes};
    f->actor=(struct cp_actor){(cp_u32)getpid(),1,11,12,13,14,15};
    CHECK(!cp_initialize(&f->state,&f->lease,f->offset,&ops,f));
    CHECK(f->state.phase==CP_BOUND && !f->state.owner_bound);
    CHECK(word(f->alias+f->offset)==1024);
    CHECK(word(f->alias+f->offset+4)==word(f->alias+f->offset+8));
    for (unsigned i=4;i<CP_TABLE_BYTES;i++) CHECK(f->alias[f->offset+i]==0);
    f->reads=f->writes=0;
}
static void done(struct fixture *f)
{
    /* Test fixture teardown, separate from any original AP/module teardown claim. */
    struct s2_cap_ops backend=resource_ops(f);
    CHECK(!pthread_mutex_destroy(&f->display_lock));
    if (f->resource_state.published) {
        CHECK(s2_cap_release(&f->resource_state,&backend,&f->resource_lease)==-EBUSY);
        CHECK(f->resource_pins==1);
    } else {
        CHECK(!s2_cap_release(&f->resource_state,&backend,&f->resource_lease));
        CHECK(!f->resource_pins && !s2_cap_stop(&f->resource_state));
    }
    for (unsigned i=0;i<f->packet_count;i++) if (f->packets[i].alive) free(f->packets[i].allocation);
    if (f->audio_view) {
        CHECK(!munmap(f->audio_view,DA_RESERVED)); CHECK(!munmap(f->audio_alias,DA_RESERVED)); CHECK(!close(f->audio_fd));
    }
    CHECK(!munmap(f->view,CP_SPAN)); CHECK(!munmap(f->alias,CP_SPAN)); CHECK(!close(f->fd));
}
static void *request(struct fixture *f,cp_u32 command)
{
    void *p=message(f,CP_QID,24,0x80306abcu); p32((unsigned char *)p+4,command); return p;
}
static void *sync_request(struct fixture *f)
{
    static const cp_u32 header[5]={1024,1023,1023,1023,0};
    void *p=message(f,CP_SYNC_QID,4096,CP_SYNC_SOURCE);
    memset(p,0xa6,4096); p64(p,f->lease.logical); p64((unsigned char *)p+8,1);
    memcpy((unsigned char *)p+16,header,20); return p;
}
static int dispatch(struct fixture *f,int sync,cp_u32 qid,void *p)
{
    cp_u32 src=p ? word((unsigned char *)p-12) : 0;
    int bytes=p ? (int)word((unsigned char *)p-8) : 0;
    return cp_dispatch(&f->state,&f->actor,sync,qid,src,p,bytes,&ops,f);
}
static void receiver(struct fixture *f,cp_u32 command)
{
    void *p=f->enqueued; struct packet *m=packet(f,p);
    CHECK(m->queued && f->state.last.published && f->state.last.reply_owner==CP_OWNER_AP_QUEUE);
    if (command==1) {
        CHECK(m->qid==CP_SYNC_SOURCE && m->bytes==24);
        CHECK(word((unsigned char *)p-12)==CP_SYNC_QID);
        CHECK(!memcmp(p,f->alias+f->offset,20) && word((unsigned char *)p+20)==0);
    } else {
        CHECK(m->qid==0x80306abcu && m->bytes==(command==0x1000 ? 16u : 8u));
        CHECK(word((unsigned char *)p-12)==CP_QID && word(p)==1 && word((unsigned char *)p+4)==command);
        if (command==0x1000) { cp_u64 address; memcpy(&address,(unsigned char *)p+8,8); CHECK(address==f->lease.logical); }
    }
    m->queued=0; f->enqueued=NULL;
    CHECK(!release(f,m->qid,p)); f->receiver_frees++;
}
static void stage(struct fixture *f,unsigned count)
{
    for (unsigned n=0;n<count;n++) {
        cp_u32 command=n==0 ? 0x1000 : n==1 ? 0x1001 : n==2 ? 1 : 0x1002;
        void *p=n==2 ? sync_request(f) : request(f,command);
        CHECK(!dispatch(f,0,n==2 ? CP_SYNC_QID : CP_QID,p)); receiver(f,command);
    }
}
static void normal(void)
{
    struct fixture f; init(&f); stage(&f,4);
    CHECK(f.state.phase==CP_ENABLED && f.state.lease_published && !f.state.quarantined);
    CHECK(f.state.owner_bound && cp_actor_equal(&f.actor,&f.state.owner));
    CHECK(f.state.replies==4 && f.state.request_frees==4 && f.receiver_frees==4 && f.frees==8);
    CHECK(f.publishes==1 && f.queue_checks==8 && word(f.alias+f.offset+4)==1023);
    CHECK(word(f.alias+f.offset+4)==word(f.alias+f.offset+8));
    done(&f);
}
static void malformed(void)
{
    for (unsigned n=0;n<18;n++) {
        struct fixture f; void *p; unsigned char before[4096],table[20]; int rc;
        init(&f); p=n>=12 ? sync_request(&f) : request(&f,0x1000);
        cp_u32 qid=n>=12 ? CP_SYNC_QID : CP_QID;
        if (n>=12) { stage(&f,2); f.reads=f.writes=0; }
        switch(n) {
        case 0:p32(p,1);break;
        case 1:p32((unsigned char *)p+4,0x1003);break;
        case 2:p64((unsigned char *)p+8,1);break;
        case 3:p64((unsigned char *)p+16,1);break;
        case 4:p32((unsigned char *)p-12,0x80305fff);break;
        case 5:p32((unsigned char *)p-12,0x80307000);break;
        case 6:qid=0x90040000;break;
        case 7:p32((unsigned char *)p-8,23);break;
        case 8:f.actor.is_im=0;break;
        case 9:p32((unsigned char *)p+4,0x1001);break;
        case 10:p32((unsigned char *)p+4,0x1002);break;
        case 11:break;
        case 12:p64(p,f.lease.logical+4096);break;
        case 13:p64((unsigned char *)p+8,2);break;
        case 14:p32((unsigned char *)p+16,1023);break;
        case 15:p32((unsigned char *)p-12,0x82850750);break;
        case 16:p32((unsigned char *)p-8,4095);break;
        case 17:f.state.borrowers=1; qid=CP_QID; p32((unsigned char *)p-12,0x80306abc); p32((unsigned char *)p-8,24); p32(p,0); p32((unsigned char *)p+4,0x1001); memset((unsigned char *)p+8,0,16); f.state.phase=CP_ADDRESS_SENT;break;
        }
        unsigned bytes=packet(&f,p)->bytes; memcpy(before,p,bytes); memcpy(table,f.alias+f.offset,20);
        rc=dispatch(&f,n==11,qid,p);
        CHECK(!memcmp(before,p,bytes) && !memcmp(table,f.alias+f.offset,20));
        if (n==6) {
            CHECK(rc==CP_BAD && !f.state.quarantined && !f.enqueued && packet(&f,p)->alive);
            struct cp_record outside=f.state.first_outside;
            CHECK(outside.request_pointer==(cp_u64)(unsigned long)p && outside.request_owner==CP_OWNER_CALLER);
            stage(&f,4);
            CHECK(f.state.phase==CP_ENABLED && !f.state.quarantined && !f.state.first_failure.sequence);
            CHECK(!memcmp(&outside,&f.state.first_outside,sizeof(outside)));
            done(&f); continue;
        }
        CHECK(rc && f.state.quarantined && !f.enqueued && packet(&f,p)->alive);
        CHECK(f.state.first_failure.request_pointer==(cp_u64)(unsigned long)p);
        CHECK(f.state.first_failure.request_owner==CP_OWNER_CALLER);
        struct cp_record first=f.state.first_failure;
        void *another=request(&f,0x1000);
        CHECK(dispatch(&f,0,CP_QID,another)==CP_QUARANTINED);
        CHECK(!memcmp(&first,&f.state.first_failure,sizeof(first)) && packet(&f,another)->alive);
        done(&f);
    }
}
static void outside_endpoints(void)
{
    struct fixture f; init(&f);
    unsigned char table[20]; memcpy(table,f.alias+f.offset,20);
    struct cp_actor owner=f.actor;
    for (unsigned i=0;i<4;i++) {
        void *p=request(&f,0x1000); unsigned char before[24]; memcpy(before,p,24);
        if (i==2) memset(&f.actor,0,sizeof(f.actor));
        CHECK(dispatch(&f,i&1,0x90030001+i,p)==CP_BAD);
        CHECK(!f.state.quarantined && !f.state.owner_bound && f.state.phase==CP_BOUND);
        CHECK(!f.enqueued && packet(&f,p)->alive && !memcmp(before,p,24));
        CHECK(!memcmp(table,f.alias+f.offset,20) && !f.state.first_failure.sequence);
        f.actor=owner;
    }
    CHECK(f.state.unknown==4 && f.state.synchronous_rejected==2 && f.state.caller_retained==4);
    struct cp_record first=f.state.first_outside;
    stage(&f,4);
    CHECK(f.state.phase==CP_ENABLED && !f.state.quarantined && !memcmp(&first,&f.state.first_outside,sizeof(first)));
    done(&f);
    init(&f);
    unsigned char *p=message(&f,0x9061003c,40,0x81cf6147);
    for (unsigned i=0;i<40;i++) p[i]=(unsigned char)(0x80+i);
    CHECK(dispatch(&f,0,0x9061003c,p)==CP_BAD);
    CHECK(!f.state.quarantined && !f.state.owner_bound && !f.enqueued && packet(&f,p)->alive);
    CHECK(f.state.first_outside.raw_bytes==40 && !memcmp(f.state.first_outside.raw,p,40));
    CHECK(f.state.first_outside.raw[39]==0xa7);
    done(&f);
}
static void failures(void)
{
    for (unsigned n=0;n<11;n++) {
        struct fixture f; void *p; unsigned char before[20]; int rc;
        init(&f);
        if (n>=6) stage(&f,2);
        p=n>=6 ? sync_request(&f) : request(&f,0x1000);
        f.reads=f.writes=f.queue_checks=0; memcpy(before,f.alias+f.offset,20);
        switch(n) {
        case 0:f.fail_allocate=1;break;
        case 1:f.null_allocate=1;break;
        case 2:f.bad_queue=1;break;
        case 3:f.bad_queue=2;break;
        case 4:f.fail_publish=1;break;
        case 5:f.fail_send=1;break;
        case 6:f.fail_send=1;break;
        case 7:f.fail_send=1;f.fail_reply_free=1;break;
        case 8:f.fail_request_free=1;break;
        case 9:f.corrupt_read=3;break;
        case 10:f.corrupt_read=3;f.fail_write=2;break;
        }
        rc=dispatch(&f,0,n>=6 ? CP_SYNC_QID : CP_QID,p);
        CHECK(rc && f.state.quarantined && !f.state.pending);
        CHECK(f.state.first_failure.request_pointer==(cp_u64)(unsigned long)p);
        if (n==8) {
            CHECK(f.state.last.published && f.state.phase==CP_HEADER_SYNCED && f.enqueued);
            CHECK(f.state.last.request_owner==CP_OWNER_PROVIDER && f.state.last.request_free_rc==-76);
            CHECK(memcmp(before,f.alias+f.offset,20)); receiver(&f,1);
        } else {
            CHECK(!f.enqueued && packet(&f,p)->alive && f.state.last.request_owner==CP_OWNER_CALLER);
            if (n==10) CHECK(f.state.last.table_uncertain && f.state.last.rollback_rc==-72);
            else CHECK(!memcmp(before,f.alias+f.offset,20));
            if (n==7) {
                CHECK(f.state.last.reply_owner==CP_OWNER_PROVIDER && f.state.last.reply_free_rc==-77);
                CHECK(f.state.last.reply_pointer && packet(&f,(void *)(unsigned long)f.state.last.reply_pointer)->alive);
            }
        }
        if (n==5) CHECK(f.state.lease_published && f.state.phase==CP_BOUND);
        done(&f);
    }
}
static void actors(void)
{
    for (unsigned n=0;n<6;n++) {
        struct fixture f; init(&f); stage(&f,1);
        switch(n) {
        case 0:f.actor.tgid++;break; case 1:f.actor.start_time++;break;
        case 2:f.actor.start_boottime++;break; case 3:f.actor.self_exec_id++;break;
        case 4:f.actor.leader_cookie++;break; case 5:f.actor.mm_cookie++;break;
        }
        void *p=request(&f,0x1001); CHECK(dispatch(&f,0,CP_QID,p)==CP_BAD); CHECK(packet(&f,p)->alive); done(&f);
    }
    struct fixture f; init(&f); stage(&f,1);
    pid_t pid=fork(); CHECK(pid>=0);
    if (!pid) { f.actor.tgid=(cp_u32)getpid(); void *p=request(&f,0x1001); _exit(dispatch(&f,0,CP_QID,p)==CP_BAD ? 0 : 1); }
    int status; CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0); done(&f);
}
static void *same_process_thread(void *context)
{
    struct fixture *f=context; f->actor.tgid=(cp_u32)getpid();
    void *p=request(f,0x1001);
    return (void *)(unsigned long)(dispatch(f,0,CP_QID,p)!=0);
}
static void edge_cases(void)
{
    struct fixture f; pthread_t thread; void *result;
    init(&f); stage(&f,1);
    CHECK(!pthread_create(&thread,NULL,same_process_thread,&f));
    CHECK(!pthread_join(thread,&result) && result==NULL);
    receiver(&f,0x1001); CHECK(f.state.phase==CP_STOPPED); done(&f);
    init(&f); f.reenter=1;
    void *p=request(&f,0x1000);
    CHECK(dispatch(&f,0,CP_QID,p)==CP_QUARANTINED);
    CHECK(f.state.last.published && f.state.last.request_owner==CP_OWNER_FREED);
    CHECK(f.state.first_failure.request_pointer==(cp_u64)(unsigned long)f.nested_request);
    CHECK(f.state.first_failure.request_owner==CP_OWNER_CALLER && packet(&f,f.nested_request)->alive);
    receiver(&f,0x1000); done(&f);
    for (unsigned field=0;field<4;field++) {
        init(&f); f.bad_queue=1; f.bad_queue_field=(int)field;
        void *input=request(&f,0x1000);
        CHECK(dispatch(&f,0,CP_QID,input)==CP_BUSY && !f.enqueued && packet(&f,input)->alive);
        CHECK(f.state.last.queue_rc==CP_BUSY); done(&f);
    }
    init(&f);
    void *refused=request(&f,0x1000);
    CHECK(cp_refuse(&f.state,&f.actor,0,CP_QID,0x80306abc,refused,24,CP_BUSY)==CP_BUSY);
    CHECK(f.state.first_failure.request_pointer==(cp_u64)(unsigned long)refused && packet(&f,refused)->alive);
    done(&f);
    init(&f);
    CHECK(cp_dispatch(&f.state,&f.actor,0,CP_QID,0x80306abc,NULL,24,&ops,&f)==CP_BAD);
    CHECK(!f.state.owner_bound && f.state.first_failure.request_owner==CP_OWNER_NONE); done(&f);
    init(&f);
    struct cp_resource bad=f.lease; struct cp_state fresh={0}; unsigned old_writes=f.writes;
    bad.generation=0; CHECK(cp_initialize(&fresh,&bad,f.offset,&ops,&f)==CP_BAD);
    bad=f.lease; bad.physical+=4096; CHECK(cp_initialize(&fresh,&bad,f.offset,&ops,&f)==CP_BAD);
    CHECK(!fresh.phase && old_writes==f.writes);
    struct s2_cap_lease stale=f.resource_lease; unsigned char byte;
    stale.generation++; CHECK(s2_cap_read(&f.resource_state,&stale,0,&byte,1)==-ESTALE);
    done(&f);
}
#include "hdmi_cases.h"
#include "hdmi_tc_cases.h"
#include "dmm_cases.h"
#include "display_cases.h"
#include "imaging_cases.h"
#include "imaging_param_cases.h"
#include "shift_reset_cases.h"
#include "direct_zoom_cases.h"
#include "parameter_mode_cases.h"
#include "callback_4070_cases.h"
#include "cec_cases.h"
#include "release_cases.h"
#include "selector_cases.h"
#include "cold_cases.h"
#include "tracking_cases.h"
#include "af_area_4022_cases.h"
int main(void)
{
    CHECK(cp_parameters_valid(1,CP_MODEL,0));
    CHECK(!cp_parameters_valid(1,CP_MODEL,~0ULL)); CHECK(!cp_parameters_valid(0,CP_MODEL,0));
    CHECK(!cp_parameters_valid(1,"wrong",0)); CHECK(!cp_parameters_valid(1,CP_MODEL,1));
    CHECK(!cp_parameters_valid(1,CP_MODEL,CP_SPAN));
    normal(); malformed(); outside_endpoints(); failures(); actors(); edge_cases(); hdmi_cases(); hdmi_tc_cases(); dmm_cases(); display_cases(); imaging_cases(); imaging_param_cases(); shift_reset_cases(); direct_zoom_cases(); parameter_mode_cases(); callback_4070_cases(); cec_cases(); release_cases(); selector_cases(); cold_cases(); tracking_cases(); af_area_4022_cases();
    printf("CP_CAPID_HOST_PASS {\"checks\":%u,\"display_commands\":%u,\"mixed_services\":true,\"shared_backing\":true,\"receiver_free\":true,\"native_kernel_run\":false}\n",checks,DC_SLOTS);
    return 0;
}
