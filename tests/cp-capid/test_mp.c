/* SPDX-License-Identifier: GPL-2.0-only */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdatomic.h>
#include "mp_state.h"
static _Atomic unsigned checks, consumed;
#define CHECK(x) do { checks++; if (!(x)) { fprintf(stderr,"MP FAIL %d: %s\n",__LINE__,#x); abort(); } } while (0)
struct packet { void *allocation,*body; cp_u32 qid; unsigned bytes,alive,queued; };
struct fixture {
    struct cp_state state; struct cp_mp_state *mp; struct cp_actor actor;
    struct da_identity audio; unsigned char table[CP_TABLE_BYTES];
    struct packet packets[256]; unsigned packets_n;
    pthread_mutex_t lock; int socket[2];
    unsigned allocations,queues,sends,internal_frees,request_frees,reply_frees;
    struct cp_queue queue_status[2]; int queue_rc[2],queue_override;
    int fault,stop; void *input,*nested,*internal;
    unsigned update_allocations,update_frees;
    int update_fail_allocate,update_fail_free,update_metadata_fault,update_alias;
    unsigned char gain[2],ae[4],strobe;
};
static cp_u32 word(const void *p) { cp_u32 v; memcpy(&v,p,4); return v; }
static void put(void *p,cp_u32 v) { memcpy(p,&v,4); }
static struct packet *packet(struct fixture *f,void *p)
{
    for (unsigned i=0;i<f->packets_n;i++) if (f->packets[i].body==p && f->packets[i].alive) return &f->packets[i];
    CHECK(0); return NULL;
}
static void *message(struct fixture *f,cp_u32 qid,unsigned bytes,cp_u32 src)
{
    CHECK(f->packets_n<256); struct packet *p=&f->packets[f->packets_n++];
    p->allocation=calloc(1,bytes+64); CHECK(p->allocation); p->body=(unsigned char *)p->allocation+64;
    p->qid=qid; p->bytes=bytes; p->alive=1;
    put((unsigned char *)p->body-12,src); put((unsigned char *)p->body-8,bytes); return p->body;
}
static int read_table(void *c,cp_u64 off,void *out,size_t n)
{ struct fixture *f=c; CHECK(off+n<=sizeof(f->table)); memcpy(out,f->table+off,n); return 0; }
static int write_table(void *c,cp_u64 off,const void *in,size_t n)
{ struct fixture *f=c; CHECK(off+n<=sizeof(f->table)); memcpy(f->table+off,in,n); return 0; }
static int publish(void *c) { (void)c; return 0; }
static int audio_identity(void *c,struct da_identity *out) { *out=((struct fixture *)c)->audio; return 0; }
static int audio_transport(void *c,const struct da_actor *a,int sync,da_u32 qid,da_u32 src,
                           void *body,int bytes,struct da_record *out,const struct da_guard *g)
{ (void)c;(void)a;(void)sync;(void)qid;(void)src;(void)body;(void)bytes;(void)out;(void)g;return CP_BAD; }
static const struct cp_ops ops;
static int allocate(void *c,cp_u32 qid,void **out,unsigned n)
{
    struct fixture *f=c; unsigned at=++f->allocations;
    CHECK((qid==MPC_QID && n==4) || (qid==MPS_DESTINATION && n==CP_MP_BYTES));
    CHECK(at==1 || at==2);
    if ((f->fault==1 && at==1) || (f->fault==2 && at==2)) return -74;
    if ((f->fault==3 && at==1) || (f->fault==4 && at==2)) { *out=NULL; return 0; }
    if ((f->fault==7 && at==1) || (f->fault==8 && at==2)) { *out=f->input; return 0; }
    if (f->fault==9 && at==2) { *out=f->internal; return 0; }
    if (f->fault==10 && at==1) { *out=f->mp; return 0; }
    if (f->fault==11 && at==2) { *out=&f->state; return 0; }
    *out=message(f,qid,n,0); if (at==1) f->internal=*out;
    return (f->fault==5 && at==1) || (f->fault==6 && at==2) ? -74 : 0;
}
static void source(void *c,void *body,cp_u32 src)
{ packet(c,body); put((unsigned char *)body-12,src); }
static int info(void *c,void *body,cp_u32 *src,int *bytes)
{
    struct fixture *f=c; struct packet *p=packet(f,body);
    *src=word((unsigned char *)body-12); *bytes=(int)word((unsigned char *)body-8);
    if ((f->fault==12 && p->bytes==4) || (f->fault==14 && p->bytes==CP_MP_BYTES)) --*bytes;
    if ((f->fault==13 && p->bytes==4) || (f->fault==15 && p->bytes==CP_MP_BYTES)) ++*src;
    return 0;
}
static void *request(struct fixture *f)
{ void *p=message(f,MPS_QID,8,MPS_SOURCE); put((unsigned char *)p+4,8); return p; }
static int dispatch(struct fixture *f,void *p)
{ f->input=p; return cp_dispatch(&f->state,&f->actor,0,MPS_QID,MPS_SOURCE,p,8,&ops,f); }
static int queue(void *c,cp_u32 qid,struct cp_queue *q)
{
    struct fixture *f=c; CHECK(qid==MPS_DESTINATION && f->queues<2);
    unsigned at=f->queues++; memset(q,0,sizeof(*q));
    if (f->queue_override) *q=f->queue_status[at];
    else {
        for (unsigned i=0;i<f->packets_n;i++) if (f->packets[i].alive && f->packets[i].queued) q->queued++;
        q->async_callbacks=q->queued ? 0 : 1;
    }
    if ((f->fault==16 && f->queues==1) || (f->fault==17 && f->queues==2)) q->broadcast=1;
    if (f->fault==19 && f->queues==1) f->mp->registry.revision++;
    if (f->fault==20 && f->queues==2) f->mp->control.pending_actions=1;
    if (f->fault==21 && f->queues==1) f->audio.instance++;
    if (f->fault==22 && f->queues==2) f->state.lease.generation++;
    if (f->fault==23 && f->queues==1) {
        f->nested=request(f);
        CHECK(cp_dispatch(&f->state,&f->actor,0,MPS_QID,MPS_SOURCE,f->nested,8,&ops,f)==CP_BUSY);
    }
    if (f->fault==24 && f->queues==1) {
        f->nested=request(f);
        CHECK(cp_dispatch(&f->state,&f->actor,0,0x99999999,MPS_SOURCE,f->nested,8,&ops,f)==CP_BAD);
        CHECK(!f->state.quarantined);
    }
    if (f->fault==31) f->stop=1;
    if (f->fault==32) f->mp->no_frame.held_buffers=1;
    return f->queue_rc[at];
}
struct wire { void *body; cp_u32 qid; unsigned bytes; };
static int send_message(void *c,cp_u32 qid,void *body)
{
    struct fixture *f=c; struct packet *p=packet(f,body); ++f->sends;
    CHECK(qid==MPS_DESTINATION && p->qid==qid && p->bytes==CP_MP_BYTES && !p->queued);
    CHECK(f->mp->registry.fullsync_flag==1);
    if (f->fault==18 || f->fault==29 || f->fault==30) return -75;
    p->queued=1; struct wire w={body,qid,p->bytes};
    CHECK(send(f->socket[0],&w,sizeof(w),0)==sizeof(w));
    if (f->fault==25) {
        f->nested=request(f);
        CHECK(cp_dispatch(&f->state,&f->actor,0,MPS_QID,MPS_SOURCE,f->nested,8,&ops,f)==CP_BUSY);
    }
    if (f->fault==26) f->mp->control.current_state=MPC_NORMAL;
    return 0;
}
static int release(void *c,cp_u32 qid,void *body)
{
    struct fixture *f=c; struct packet *p=packet(f,body); CHECK(qid==p->qid && !p->queued);
    if (qid==MPC_QID && (f->fault==27 || f->fault==30)) return -76;
    if (qid==MPS_QID && f->fault==28) return -77;
    if (qid==MPS_DESTINATION && f->fault==29) return -78;
    if ((qid==MPC_QID && f->fault==33) || (qid==MPS_QID && f->fault==34)) {
        f->nested=request(f);
        CHECK(cp_dispatch(&f->state,&f->actor,0,MPS_QID,MPS_SOURCE,f->nested,8,&ops,f)==CP_BUSY);
    }
    if (qid==MPC_QID) f->internal_frees++;
    else if (qid==MPS_QID) f->request_frees++;
    else f->reply_frees++;
    free(p->allocation); p->alive=0; p->allocation=NULL; return 0;
}
static int interrupted(void *c) { return ((struct fixture *)c)->stop; }
static const struct cp_ops ops={.read=read_table,.write=write_table,.publish=publish,.queue=queue,
    .allocate=allocate,.source=source,.send=send_message,.release=release,.interrupted=interrupted,
    .dmm_identity=audio_identity,.dmm_transport=audio_transport,.message_info=info,.mp_interrupted=interrupted};
static struct fixture *init(void)
{
    struct fixture *f=calloc(1,sizeof(*f)); CHECK(f); f->mp=calloc(1,sizeof(*f->mp)); CHECK(f->mp);
    CHECK(!pthread_mutex_init(&f->lock,NULL)); CHECK(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,f->socket));
    f->actor=(struct cp_actor){(cp_u32)getpid(),1,11,12,13,14,15};
    struct cp_resource lease={23,CP_LOGICAL+0x7000,CP_PHYSICAL+0x7000,CP_TABLE_BYTES};
    CHECK(!cp_initialize(&f->state,&lease,0x7000,&ops,f)); CHECK(!cp_hdmi_create(&f->state,CP_HDMI_PROFILE));
    f->audio=(struct da_identity){.abi=DA_ABI,.size=sizeof(f->audio),.instance=0xa19f73,
        .physical=0x2c0123000ULL,.span_bytes=DA_RESERVED,.wire_bytes=DA_BYTES,.owned_bytes=DA_VIEW,
        .slots=DA_SLOTS,.flags=DA_ID_READY,.model=DA_MODEL};
    CHECK(!cp_dmm_bind(&f->state,DA_MODEL,&ops,f)); CHECK(!cp_display_bind(&f->state,CP_DISPLAY_PROFILE));
    CHECK(!cp_mp_create(&f->state,f->mp,MPS_SPARSE_PROFILE,0,&ops,f)); return f;
}
static void done(struct fixture *f)
{
    for (unsigned i=0;i<f->packets_n;i++) if (f->packets[i].alive) free(f->packets[i].allocation);
    CHECK(!pthread_mutex_destroy(&f->lock)); CHECK(!close(f->socket[0]) && !close(f->socket[1]));
    free(f->mp); free(f);
}
static void *consumer(void *context)
{
    struct fixture *f=context; struct wire w;
    CHECK(recv(f->socket[1],&w,sizeof(w),0)==sizeof(w));
    CHECK(w.qid==MPS_DESTINATION && w.bytes==55); struct packet *p=packet(f,w.body);
    CHECK(p->queued && word((unsigned char *)w.body-12)==MPS_QID);
    const unsigned char *raw=w.body; CHECK(word(raw)==1 && word(raw+4)==55);
    CHECK(word(raw+8)==7 && word(raw+12)==8);
    CHECK(!memcmp(raw+16,"\xff\xff\xff\xff\0\0\0\0",8));
    CHECK(word(raw+24)==10 && word(raw+28)==2 && !memcmp(raw+32,f->gain,2));
    CHECK(word(raw+34)==11 && word(raw+38)==4 && !memcmp(raw+42,f->ae,4));
    CHECK(word(raw+46)==12 && word(raw+50)==1 && raw[54]==f->strobe);
    p->queued=0; CHECK(!release(f,w.qid,w.body)); consumed++; return NULL;
}
static void consume(struct fixture *f)
{
    int fault=f->fault; f->fault=0; pthread_t t;
    CHECK(!pthread_create(&t,NULL,consumer,f)); CHECK(!pthread_join(t,NULL)); f->fault=fault;
}
static void reset_calls(struct fixture *f) { f->allocations=f->queues=f->sends=0; }
static void normal(void)
{
    struct fixture *f=init(); void *p=request(f); CHECK(!dispatch(f,p)); consume(f);
    CHECK(!f->state.quarantined && f->state.phase==CP_BOUND && !f->state.requests);
    CHECK(f->mp->control.current_state==4 && f->mp->control.consumed==1 && f->mp->registry.fullsync_flag==1);
    CHECK(f->mp->last.state_before==1 && f->mp->last.state_after==4);
    CHECK(f->mp->last.direct_consumer==1 && !f->mp->last.internal_enqueued);
    CHECK(f->mp->last.internal_source==MPC_SOURCE && f->mp->last.internal_size==4);
    CHECK(f->mp->last.external.request_owner==CP_OWNER_FREED && f->mp->last.internal_owner==CP_OWNER_FREED);
    CHECK(f->mp->last.external.reply_owner==CP_OWNER_AP_QUEUE && f->queues==2);
    CHECK(!f->mp->last.external.queue_rc && !f->mp->last.queue_native_rc);
    CHECK(!memcmp(&f->mp->last.external.queue,"\0\0\0\0\1\0\0\0\0\0\0\0\0\0\0\0",16));
    CHECK(f->mp->last.internal_pointer!=f->mp->last.external.request_pointer &&
        f->mp->last.internal_pointer!=f->mp->last.external.reply_pointer &&
        f->mp->last.external.reply_pointer!=f->mp->last.external.request_pointer);
    CHECK(f->mp->registry.slots[7].origin==MPS_FUNCTIONAL_SOURCE &&
        f->mp->registry.slots[7].resource==(cp_u64)(unsigned long)&f->mp->no_frame);
    memcpy(f->gain,"\x23\x81",2); memcpy(f->ae,"\x78\x56\x34\x12",4); f->strobe=0x5a;
    CHECK(!mps_scalar_write(&f->mp->registry,&f->mp->identity,10,f->gain,2));
    CHECK(!mps_scalar_write(&f->mp->registry,&f->mp->identity,11,f->ae,4));
    CHECK(!mps_scalar_write(&f->mp->registry,&f->mp->identity,12,&f->strobe,1));
    reset_calls(f); CHECK(!dispatch(f,request(f))); consume(f);
    CHECK(f->mp->control.consumed==2 && f->request_frees==2 && f->internal_frees==2 && f->reply_frees==2);
    done(f);
}
static void queue_contract(void)
{
    static const struct cp_queue valid[]={
        {0,0,0,0}, {0,1,0,0}
    };
    static const struct cp_queue invalid[]={
        {0,2,0,0}, {0,0xffffffffu,0,0}, {0,1,1,0}, {0,0,1,0},
        {0,1,2,0}, {0,1,0,1}, {0,0,0,1}, {0,1,0,2},
        {1,1,0,0}, {0xffffffffu,1,0,0}
    };
    for (unsigned a=0;a<2;a++) for (unsigned b=0;b<2;b++) {
        struct fixture *f=init(); f->queue_override=1;
        f->queue_status[0]=valid[a]; f->queue_status[1]=valid[b];
        CHECK(!dispatch(f,request(f)) && f->queues==2);
        CHECK(!f->mp->last.queue_native_rc && !f->mp->last.external.queue_rc);
        CHECK(!memcmp(&f->mp->last.external.queue,&valid[b],sizeof(valid[b])));
        consume(f); done(f);
    }
    /* These counts come from distinct live heap messages pending in the real socket. */
    struct fixture *f=init();
    for (unsigned n=0;n<8;n++) {
        reset_calls(f); CHECK(!dispatch(f,request(f)));
        CHECK(f->mp->last.external.queue.queued==n);
        CHECK(f->mp->last.external.queue.async_callbacks==(n==0));
        CHECK(!f->mp->last.external.queue_rc && !f->mp->last.queue_native_rc);
    }
    for (unsigned n=0;n<8;n++) consume(f);
    CHECK(f->mp->replies==8 && f->request_frees==8 && f->internal_frees==8 && f->reply_frees==8);
    done(f);
    for (unsigned at=0;at<2;at++) for (unsigned n=0;n<sizeof(invalid)/sizeof(invalid[0])+1;n++) {
        f=init(); f->queue_override=1; f->queue_status[0]=f->queue_status[1]=valid[1];
        int native_error=n==sizeof(invalid)/sizeof(invalid[0]);
        f->queue_status[at]=native_error ? (struct cp_queue){17,18,19,20} : invalid[n];
        f->queue_rc[at]=native_error ? -79 : 0;
        void *p=request(f); unsigned char before[8]; memcpy(before,p,8);
        CHECK(dispatch(f,p)==(native_error ? -79 : CP_BUSY));
        struct cp_mp_record *r=&f->mp->last;
        CHECK(f->queues==at+1 && !f->sends && !r->external.published && f->mp->quarantined);
        CHECK(r->queue_native_rc==(native_error ? -79 : 0));
        CHECK(r->external.queue_rc==(native_error ? -79 : CP_BUSY));
        CHECK(!memcmp(&r->external.queue,&f->queue_status[at],sizeof(r->external.queue)));
        CHECK(r->external.request_owner==CP_OWNER_CALLER && packet(f,p)->alive && !memcmp(p,before,8));
        CHECK(r->external.reply_owner==CP_OWNER_FREED && r->internal_owner==CP_OWNER_FREED);
        CHECK(f->allocations==2 && f->reply_frees==1 && f->internal_frees==1 && !f->request_frees);
        CHECK(!r->external.reply_free_rc && !r->internal_free_rc && !r->external.rollback_rc);
        CHECK(r->external.send_rc==CP_NOT_CALLED && r->external.request_free_rc==CP_NOT_CALLED);
        CHECK(!r->flag_after && r->state_before==1 && r->state_after==1 && !r->direct_consumer);
        CHECK(!f->state.quarantined && !f->state.requests);
        CHECK(!memcmp(r,&f->mp->first_failure,sizeof(*r)));
        done(f);
    }
    f=init(); f->fault=1;
    CHECK(dispatch(f,request(f)) && !f->queues);
    CHECK(f->mp->last.queue_native_rc==CP_NOT_CALLED && f->mp->last.external.queue_rc==CP_NOT_CALLED);
    done(f);
}
static void failures(void)
{
    for (int n=1;n<=32;n++) {
        struct fixture *f=init(); f->fault=n; void *p=request(f); unsigned char before[8]; memcpy(before,p,8);
        int rc=dispatch(f,p); struct cp_mp_record *r=&f->mp->last;
        if (n==24) { CHECK(!rc); consume(f); CHECK(!f->mp->quarantined); done(f); continue; }
        CHECK(rc && f->mp->quarantined && !f->mp->pending && !f->state.quarantined);
        CHECK(!f->state.requests && f->state.phase==CP_BOUND && packet(f,p)->alive && !memcmp(before,p,8));
        if (n>=25 && n<=28) {
            CHECK(r->external.published && r->flag_after==1 && r->external.rollback_rc==CP_NOT_CALLED);
            CHECK(!f->request_frees);
            if (n==28) CHECK(r->external.request_owner==CP_OWNER_UNCERTAIN && r->external.request_free_rc==-77);
            else CHECK(r->external.request_owner==CP_OWNER_CALLER && r->external.request_free_rc==CP_NOT_CALLED);
            if (n>=27) CHECK(r->direct_consumer && f->mp->control.current_state==4 && f->mp->control.consumed==1);
            consume(f);
        } else {
            CHECK(!r->external.published && r->flag_after==0 && !f->mp->control.consumed);
            CHECK(r->external.request_owner==CP_OWNER_CALLER);
            if (n>=5 && n<=11) CHECK(r->allocation_uncertain);
        }
        struct cp_mp_record first=f->mp->first_failure; reset_calls(f);
        CHECK(dispatch(f,request(f))==CP_QUARANTINED);
        CHECK(!memcmp(&first,&f->mp->first_failure,sizeof(first)));
        done(f);
    }
}
static void framing_and_owners(void)
{
    for (unsigned bytes=1;bytes<8;bytes++) {
        struct fixture *f=init(); void *p=message(f,MPS_QID,bytes,MPS_SOURCE);
        CHECK(cp_dispatch(&f->state,&f->actor,0,MPS_QID,MPS_SOURCE,p,(int)bytes,&ops,f)==CP_BAD);
        CHECK(f->mp->last.external.raw_bytes==bytes && !f->allocations && !f->state.quarantined);
        done(f);
    }
    for (unsigned n=0;n<18;n++) {
        struct fixture *f=init(); CHECK(!dispatch(f,request(f))); consume(f); reset_calls(f);
        void *p=request(f); int sync=0,size=8; cp_u32 src=MPS_SOURCE;
        switch(n) {
        case 0:sync=1;break; case 1:size=7;break; case 2:size=9;break;
        case 3:src++;break; case 4:put(p,1);break; case 5:put((unsigned char *)p+4,9);break;
        case 6:f->actor.tgid++;break; case 7:f->actor.start_time++;break;
        case 8:f->actor.start_boottime++;break; case 9:f->actor.self_exec_id++;break;
        case 10:f->actor.leader_cookie++;break; case 11:f->actor.mm_cookie++;break;
        case 12:f->actor.is_im=0;break; case 13:f->mp->lease.generation++;break;
        case 14:f->mp->identity.instance++;break; case 15:f->mp->no_frame.identity.actor++;break;
        case 16:f->mp->no_frame.available_frames=1;break; case 17:f->mp->registry.slots[7].payload[0]=0;break;
        }
        CHECK(cp_dispatch(&f->state,&f->actor,sync,MPS_QID,src,p,size,&ops,f));
        CHECK(!f->state.quarantined && !f->allocations && packet(f,p)->alive);
        CHECK(f->mp->registry.fullsync_flag==1 && f->mp->control.consumed==1); done(f);
    }
    struct fixture *f=init(); CHECK(!dispatch(f,request(f))); consume(f);
    pid_t pid=fork(); CHECK(pid>=0);
    if (!pid) { reset_calls(f); f->actor.tgid=(cp_u32)getpid(); _exit(dispatch(f,request(f))==CP_BAD ? 0 : 1); }
    int status; CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status)); done(f);
}
static void *worker(void *c)
{
    struct fixture *f=c;
    for (unsigned i=0;i<8;i++) {
        CHECK(!pthread_mutex_lock(&f->lock)); reset_calls(f);
        CHECK(!dispatch(f,request(f))); consume(f); CHECK(!pthread_mutex_unlock(&f->lock));
    }
    return NULL;
}
static void concurrency_and_preflight(void)
{
    struct fixture *f=init(); pthread_t a,b;
    CHECK(!pthread_create(&a,NULL,worker,f)); CHECK(!pthread_create(&b,NULL,worker,f));
    CHECK(!pthread_join(a,NULL) && !pthread_join(b,NULL));
    CHECK(f->mp->control.consumed==16 && f->mp->request_frees==16); done(f);
    f=init(); CHECK(!dispatch(f,request(f))); consume(f); reset_calls(f);
    f->mp->control.pending_actions=1; struct mpc_control before=f->mp->control;
    CHECK(dispatch(f,request(f))==MPC_BAD && !f->sends && f->allocations==1);
    CHECK(!memcmp(&before,&f->mp->control,sizeof(before)) && f->mp->registry.fullsync_flag==1); done(f);
    f=init(); CHECK(!dispatch(f,request(f))); consume(f); reset_calls(f);
    f->mp->control.current_state=MPC_INIT; f->mp->registry.control_state=MPC_INIT;
    f->mp->control.pending_actions=2; f->mp->control.actions[1].actor=17;
    f->mp->control.actions[1].argument=123;
    CHECK(!dispatch(f,request(f))); consume(f);
    CHECK(!f->mp->control.pending_actions && !f->mp->control.actions[1].actor &&
          f->mp->control.actions[1].argument==123 && f->mp->control.current_state==4); done(f);
}
static void release_reentry(void)
{
    for (int fault=33;fault<=34;fault++) {
        struct fixture *f=init(); f->fault=fault; void *p=request(f);
        int rc=dispatch(f,p);
        CHECK(f->mp->quarantined && f->mp->last.external.published && !f->state.quarantined);
        CHECK(f->mp->first_failure.external.request_pointer==(cp_u64)(unsigned long)f->nested);
        CHECK(f->mp->first_failure.external.request_owner==CP_OWNER_CALLER && packet(f,f->nested)->alive);
        if (fault==33) {
            CHECK(rc==CP_QUARANTINED && !f->request_frees && packet(f,p)->alive);
            CHECK(f->mp->last.external.request_owner==CP_OWNER_CALLER);
        } else {
            CHECK(!rc && f->request_frees==1 && f->mp->last.external.request_owner==CP_OWNER_FREED);
        }
        consume(f); done(f);
    }
}
static void control_matrix(void)
{
    const unsigned char op3[4]={3,0,0,0}; struct mpc_owner owner={1,2,3};
    for (unsigned state=1;state<=4;state++) for (unsigned boot=0;boot<256;boot++) for (unsigned mask=0;mask<8;mask++) {
        struct mpc_control c={0},before,after,again;
        CHECK(!mpc_initialize(&c,&owner,MPC_PROFILE,boot)); c.current_state=state; c.pending_actions=mask;
        for (unsigned i=0;i<3;i++) { c.actions[i].actor=i+1; c.actions[i].argument=100+i; }
        before=c; unsigned cancel=0;
        if ((state==1 || state==3) && !(boot&1)) cancel=2|(state==3 ? 4u : 0u);
        int rc=mpc_consume_op3(&c,&owner,MPC_QID,MPC_SOURCE,0,op3,4);
        if (mask&~cancel) CHECK(rc==MPC_BAD && !memcmp(&c,&before,sizeof(c)));
        else {
            CHECK(!rc && c.current_state==(cancel ? 4 : state) && !c.pending_actions && c.consumed==1);
            CHECK(!mpc_readback(&c,&owner,&after) && !mpc_readback(&c,&owner,&again));
            CHECK(!memcmp(&c,&after,sizeof(c)) && !memcmp(&after,&again,sizeof(c)));
            for (unsigned i=0;i<3;i++) CHECK(!c.actions[i].actor && c.actions[i].argument==100+i);
        }
    }
}
#include "mp_update_cases.h"
int main(int argc,char **argv)
{
    if (argc==2) {
        captured_update(argv[1]); puts("CP_MP_CAPTURED_UPDATE_HOST_PASS actual_capture_consumed=1 original_RTOS=0");
        return 0;
    }
    CHECK(argc==1);
    CHECK(cp_mp_parameters_valid(CP_MP_DISABLED,-1) && cp_mp_parameters_valid(MPS_SPARSE_PROFILE,0));
    CHECK(cp_mp_parameters_valid(MPS_SPARSE_PROFILE,255) && !cp_mp_parameters_valid(MPS_SPARSE_PROFILE,-1));
    CHECK(!cp_mp_parameters_valid(MPS_SPARSE_PROFILE,256) && !cp_mp_parameters_valid("unknown",0));
    struct fixture *f=init(); f->state.mp=NULL;
    struct cp_mp_state *fresh=calloc(1,sizeof(*fresh)); CHECK(fresh);
    CHECK(cp_mp_create(&f->state,fresh,MPS_SPARSE_PROFILE,-1,&ops,f)==CP_BAD);
    f->state.display_enabled=0;
    CHECK(cp_mp_create(&f->state,fresh,MPS_SPARSE_PROFILE,0,&ops,f)==CP_BAD);
    f->state.display_enabled=1; f->state.audio.enabled=0;
    CHECK(cp_mp_create(&f->state,fresh,MPS_SPARSE_PROFILE,0,&ops,f)==CP_BAD);
    f->state.audio.enabled=1; f->state.hdmi.wrapper.parameter=(void *)1;
    CHECK(cp_mp_create(&f->state,fresh,MPS_SPARSE_PROFILE,0,&ops,f)==CP_BAD);
    f->state.hdmi.wrapper.parameter=&f->state.hdmi.parameter;
    free(fresh);
    CHECK(cp_dispatch(&f->state,&f->actor,0,MPS_QID,MPS_SOURCE,request(f),8,&ops,f)==CP_BAD);
    CHECK(!f->state.quarantined && !f->allocations); f->state.mp=f->mp; done(f);
    normal(); queue_contract(); failures(); framing_and_owners(); concurrency_and_preflight(); release_reentry(); control_matrix(); update_cases();
    printf("CP_MP_HOST_PASS {\"checks\":%u,\"queue_consumed\":%u,\"payload_bytes\":55,\"control_matrix\":8192,\"internal_enqueued\":false,\"direct_consumer\":true,\"native_OSAL\":false,\"original_AP\":false,\"vm_started\":false}\n",checks,consumed);
    return 0;
}
