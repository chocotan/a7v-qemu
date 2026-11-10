/* SPDX-License-Identifier: GPL-2.0-only */
#include "mp_state.h"
/* The first member keeps the existing owned-packet/lease adapters unchanged. */
struct imaging_fixture {
    struct fixture f;
    struct cp_ops transport;
    unsigned infos, interrupts, releases;
    unsigned interrupt_at, reenter_at, corrupt_at, corrupt_field, rebind_at;
    unsigned metadata_at, mutate_at, mutate_byte;
    void *mutate_body;
    int metadata_fault, late_interrupt;
    cp_u32 nested_qid;
};
static int imaging_info(void *c,void *body,cp_u32 *source,int *bytes)
{
    struct imaging_fixture *t=c;
    struct packet *p=packet(&t->f,body);
    t->infos++;
    CHECK(p->alive && p->bytes>=8 && (p->bytes<=40 || p->bytes==216 || p->bytes==332 || p->bytes==2700) && !p->queued);
    *source=word((unsigned char *)body-12);
    *bytes=(int)p->bytes;
    if (word((unsigned char *)body-8)!=p->bytes) *bytes=(int)word((unsigned char *)body-8);
    if (!t->metadata_at || t->metadata_at==t->infos) {
        if (t->metadata_fault==1) return -91;
        if (t->metadata_fault==2) (*source)++;
        if (t->metadata_fault==3) (*bytes)--;
    }
    return 0;
}
static void *imaging_request(struct fixture *f,cp_u32 command,unsigned value,cp_u32 cookie)
{
    unsigned char *body=message(f,CP_IMAGING_QID,12,CP_IMAGING_SOURCE);
    body[0]=5; p16(body+2,command); p32(body+4,cookie); body[8]=(unsigned char)value;
    return body;
}
static void *imaging_request401c(struct fixture *f,cp_u32 cookie)
{
    unsigned char *body=message(f,CP_IMAGING_QID,24,CP_IMAGING_SOURCE);
    body[0]=5; p16(body+2,0x401c); p32(body+4,cookie);
    return body;
}
static int imaging_interrupt(void *c)
{
    struct imaging_fixture *t=c;
    t->interrupts++;
    if (t->reenter_at==t->interrupts) {
        struct fixture *f=&t->f;
        f->nested_request=t->nested_qid==CP_QID ? request(f,0x1000) : imaging_request(f,0x40af,1,0);
        cp_u32 qid=t->nested_qid==CP_QID ? CP_QID : CP_IMAGING_QID;
        CHECK(cp_dispatch(&f->state,&f->actor,0,qid,
            qid==CP_QID ? 0x80306abc : CP_IMAGING_SOURCE,f->nested_request,
            qid==CP_QID ? 24 : 12,&t->transport,t)==CP_BUSY);
    }
    if (t->corrupt_at==t->interrupts) {
        if (t->corrupt_field>=1 && t->corrupt_field<=6)
            t->f.state.imaging.block401c.fields[t->corrupt_field-1].raw^=0xaabbcc00u;
        else if (t->corrupt_field==7) t->f.state.imaging.block401c.accumulator.raw^=0xaabbcc00u;
        else if (t->corrupt_field==8) t->f.state.imaging.block401c.raw[15]^=1;
        else if (t->corrupt_field==9) t->f.state.bulk4063.wire[2699]^=1;
        else if (t->corrupt_field==10) t->f.state.imaging.policy416f.mode^=0x80;
        else t->f.state.imaging.word40af.raw^=0xaabbcc00u;
    }
    if (t->mutate_at==t->interrupts) ((unsigned char *)t->mutate_body)[t->mutate_byte]^=1;
    if (t->rebind_at==t->interrupts) t->f.state.imaging.generation++;
    return t->interrupt_at==t->interrupts || t->late_interrupt || t->f.state.quarantined;
}
static int imaging_release(void *c,cp_u32 qid,void *body)
{
    struct imaging_fixture *t=c;
    t->releases++;
    CHECK(qid==CP_IMAGING_QID && t->f.state.pending==1);
    int rc=release(&t->f,qid,body);
    if (t->interrupt_at==99) t->late_interrupt=1;
    if (t->reenter_at==99) {
        t->f.nested_request=imaging_request(&t->f,0x402a,0,0xffffffffu);
        CHECK(cp_dispatch(&t->f.state,&t->f.actor,0,CP_IMAGING_QID,CP_IMAGING_SOURCE,
            t->f.nested_request,12,&t->transport,t)==CP_BUSY);
    }
    return rc;
}
static void imaging_init(struct imaging_fixture *t,int enable)
{
    memset(t,0,sizeof(*t)); init(&t->f);
    t->transport=ops;
    t->transport.message_info=imaging_info;
    t->transport.interrupted=imaging_interrupt;
    t->transport.release=imaging_release;
    if (enable) CHECK(!cp_imaging_bind(&t->f.state,CP_IMAGING_PROFILE));
}
static int imaging_send(struct imaging_fixture *t,int sync,void *body)
{
    return cp_dispatch(&t->f.state,&t->f.actor,sync,CP_IMAGING_QID,
        word((unsigned char *)body-12),body,(int)word((unsigned char *)body-8),&t->transport,t);
}
static void imaging_no_bus_work(const struct imaging_fixture *t)
{
    const struct fixture *f=&t->f;
    CHECK(!f->reads && !f->writes && !f->allocations && !f->sends && !f->queue_checks && !f->publishes);
    CHECK(!f->enqueued && !f->state.replies && !f->state.reply_frees && !f->state.lease_published);
    CHECK(f->state.phase==CP_BOUND && !f->state.pending);
}
static void imaging_normal(void)
{
    static const cp_u32 commands[]={0x40b8,0x402a,0x40af,0x402a,0x40af};
    static const unsigned values[]={0,1,1,0,0};
    struct imaging_fixture t; imaging_init(&t,1);
    struct cp_imaging_state *m=&t.f.state.imaging;
    CHECK(m->enabled && !m->word40b8.known && !m->word402a.known && !m->word40af.known);
    CHECK(!m->common_dirty && !m->dirty_pending && !m->accepted);
    m->word40b8.raw=0xffffff00u; m->word402a.raw=0xaabbcc00u; m->word40af.raw=0xdeadbe00u;
    cp_u64 dirty_revision=0;
    for (unsigned n=0;n<5;n++) {
        cp_u32 cookie=commands[n]==0x402a ? (n==1 ? 0xaabbccddu : 0xffffffffu) : 0;
        void *body=imaging_request(&t.f,commands[n],values[n],cookie);
        unsigned char raw[12]; memcpy(raw,body,12);
        struct cp_resource lease=t.f.state.lease;
        unsigned char table[CP_TABLE_BYTES]; memcpy(table,t.f.alias+t.f.offset,sizeof(table));
        CHECK(!imaging_send(&t,0,body));
        struct cp_imaging_word *w=commands[n]==0x40b8 ? &m->word40b8 :
                                  commands[n]==0x402a ? &m->word402a : &m->word40af;
        CHECK(w->known==1 && w->raw==values[n] && w->revision==(n<3 ? 1u : 2u));
        if (commands[n]!=0x402a) dirty_revision++;
        CHECK(m->common_dirty==1 && m->dirty_pending==1 && m->dirty_revision==dirty_revision);
        CHECK(m->accepted==n+1 && m->handler_effects==n+1 && m->readbacks==2*(n+1));
        CHECK(t.f.state.owner_bound && cp_actor_equal(&t.f.state.owner,&t.f.actor));
        CHECK(t.f.state.last.command==commands[n] && t.f.state.last.raw_bytes==12);
        CHECK(!memcmp(t.f.state.last.raw,raw,12) && t.f.state.last.request_owner==CP_OWNER_FREED);
        CHECK(t.f.state.last.request_free_rc==0 && t.f.state.last.setter_rc==0 && t.f.state.last.readback_rc==0);
        CHECK(!t.f.state.last.published && !t.f.state.last.reply_pointer && !t.f.state.last.reply_bytes);
        CHECK(t.f.state.last.allocate_rc==CP_NOT_CALLED && t.f.state.last.send_rc==CP_NOT_CALLED);
        CHECK(t.releases==n+1 && t.f.frees==n+1 && t.f.state.request_frees==n+1);
        CHECK(!memcmp(table,t.f.alias+t.f.offset,sizeof(table)) && !memcmp(&lease,&t.f.state.lease,sizeof(lease)));
    }
    imaging_no_bus_work(&t); done(&t.f);
    imaging_init(&t,1);
    t.transport.read=NULL; t.transport.write=NULL; t.transport.publish=NULL; t.transport.queue=NULL;
    t.transport.allocate=NULL; t.transport.source=NULL; t.transport.send=NULL;
    CHECK(!imaging_send(&t,0,imaging_request(&t.f,0x402a,1,0x81020000u)));
    CHECK(t.f.state.imaging.word402a.raw==1 && !t.f.state.imaging.common_dirty &&
          !t.f.state.imaging.dirty_pending && !t.f.state.imaging.dirty_revision);
    imaging_no_bus_work(&t); done(&t.f);
}
static void bulk4139_cases(void)
{
    for (unsigned fault=0;fault<4;fault++) {
        struct imaging_fixture t;imaging_init(&t,1);
        struct cp_imaging_state before=t.f.state.imaging;
        struct cp_imaging_bulk before_bulk=t.f.state.bulk4139;
        unsigned char expected[208];unsigned i;
        unsigned char *body=message(&t.f,CP_IMAGING_QID,216,CP_IMAGING_SOURCE);
        body[0]=5;p16(body+2,0x4139);p32(body+4,0x8000001c);
        for (i=0;i<sizeof expected;i++) body[8+i]=expected[i]=(unsigned char)(i*17u+3);
        if (fault==1) t.f.fail_request_free=1;
        if (fault==2) p32(body-8,215);
        if (fault==3) { t.mutate_at=2;t.mutate_body=body;t.mutate_byte=215; }
        int rc=imaging_send(&t,0,body);
        if (fault) {
            CHECK(rc && !memcmp(&before,&t.f.state.imaging,sizeof before));
            CHECK(!memcmp(&before_bulk,&t.f.state.bulk4139,sizeof before_bulk));
        } else {
            CHECK(!rc && t.f.state.bulk4139.copied==1 && t.f.state.bulk4139.revision==1);
            CHECK(!memcmp(t.f.state.bulk4139.data,expected,sizeof expected));
            CHECK(t.f.state.last.request_owner==CP_OWNER_FREED && t.f.state.last.raw_bytes==8);
        }
        imaging_no_bus_work(&t);done(&t.f);
    }
}

static void face_detection_override_cases(void)
{
    for (unsigned value=0;value<256;value++) {
        struct imaging_fixture t;imaging_init(&t,1);
        void *body=imaging_request(&t.f,0x40ed,value,0x8000001c);
        CHECK(!imaging_send(&t,0,body));
        struct cp_imaging_word *w=&t.f.state.imaging.face_detection_override;
        CHECK(w->known==1 && w->raw==(value!=0) && w->revision==1);
        CHECK(t.f.state.imaging.post_handler_event_pending==1);
        imaging_no_bus_work(&t);done(&t.f);
    }
    for (unsigned fault=0;fault<2;fault++) {
        struct imaging_fixture t;imaging_init(&t,1);
        struct cp_imaging_state before=t.f.state.imaging;
        unsigned char *body=imaging_request(&t.f,0x40ed,1,0x8000001c);
        if (!fault) t.f.fail_request_free=1; else body[11]=1;
        CHECK(imaging_send(&t,0,body));
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof before));
        imaging_no_bus_work(&t);done(&t.f);
    }
}

static void imaging_401c_normal(void)
{
    static const cp_u32 cookies[]={0x80000003u,0,0xffffffffu,0xaabbccddu};
    struct imaging_fixture t; imaging_init(&t,1);
    unsigned char shape[24]={5,0,0x1c,0x40};
    CHECK(cp_record_prefix_bytes(CP_IMAGING_QID,24,shape)==24 &&
          cp_record_prefix_bytes(CP_IMAGING_QID,23,shape)==8 && cp_record_prefix_bytes(CP_IMAGING_QID,25,shape)==8);
    p16(shape+2,0x40af);
    CHECK(cp_record_prefix_bytes(CP_IMAGING_QID,12,shape)==12 && cp_record_prefix_bytes(CP_IMAGING_QID,0,shape)==0 &&
          cp_record_prefix_bytes(CP_HDMI_QID,24,shape)==12 && cp_record_prefix_bytes(CP_RELEASE_QID,24,shape)==16);
    struct cp_imaging_state *m=&t.f.state.imaging;
    CHECK(!m->block401c.known && !m->block401c.revision && !m->block401c.post_handler_event_pending);
    CHECK(!m->block401c.accumulator.known && !m->block401c.accumulator.revision);
    m->block401c.accumulator.raw=0xaabbccddu;
    struct cp_imaging_word accumulator=m->block401c.accumulator;
    struct cp_imaging_word scalars[3]={m->word40b8,m->word402a,m->word40af};
    for (unsigned i=0;i<6;i++) {
        CHECK(!m->block401c.fields[i].known && !m->block401c.fields[i].revision);
        m->block401c.fields[i].raw=0xffffff00u+i;
    }
    memset(m->block401c.raw,0xff,16);
    struct cp_resource lease=t.f.state.lease;
    unsigned char table[CP_TABLE_BYTES]; memcpy(table,t.f.alias+t.f.offset,sizeof(table));
    for (unsigned n=0;n<4;n++) {
        if (n>=2) {
            m->block401c.accumulator.known=n==3;
            m->block401c.accumulator.revision=(cp_u64)-1;
            accumulator=m->block401c.accumulator;
        }
        void *body=imaging_request401c(&t.f,cookies[n]);
        unsigned char raw[24]; memcpy(raw,body,24);
        CHECK(!imaging_send(&t,0,body));
        for (unsigned i=0;i<6;i++)
            CHECK(m->block401c.fields[i].known==1 && m->block401c.fields[i].raw==0 &&
                  m->block401c.fields[i].revision==n+1);
        CHECK(!memcmp(&accumulator,&m->block401c.accumulator,sizeof(accumulator)));
        CHECK(!memcmp(&scalars[0],&m->word40b8,sizeof(scalars[0])) &&
              !memcmp(&scalars[1],&m->word402a,sizeof(scalars[1])) &&
              !memcmp(&scalars[2],&m->word40af,sizeof(scalars[2])));
        CHECK(m->block401c.known==1 && m->block401c.revision==n+1 &&
              m->block401c.post_handler_event_pending==1 && !memcmp(m->block401c.raw,raw+8,16));
        CHECK(m->common_dirty==1 && m->dirty_pending==1 && m->dirty_revision==n+1);
        CHECK(m->accepted==n+1 && m->handler_effects==n+1 && m->readbacks==2*(n+1));
        CHECK(t.f.state.last.command==0x401c && t.f.state.last.raw_bytes==24 &&
              !memcmp(t.f.state.last.raw,raw,24) && t.f.state.last.request_owner==CP_OWNER_FREED);
        CHECK(t.f.state.last.setter_rc==0 && t.f.state.last.readback_rc==0 && t.f.state.last.request_free_rc==0);
        CHECK(t.f.state.last.reply_owner==CP_OWNER_NONE && !t.f.state.last.reply_pointer &&
              !t.f.state.last.reply_bytes && !t.f.state.last.published);
        CHECK(t.f.state.last.allocate_rc==CP_NOT_CALLED && t.f.state.last.send_rc==CP_NOT_CALLED &&
              t.f.state.last.queue_rc==CP_NOT_CALLED);
        CHECK(t.releases==n+1 && t.f.frees==n+1 && t.f.state.request_frees==n+1);
        CHECK(!memcmp(&lease,&t.f.state.lease,sizeof(lease)) &&
              !memcmp(table,t.f.alias+t.f.offset,sizeof(table)));
    }
    imaging_no_bus_work(&t); done(&t.f);
}
static void imaging_profiles(void)
{
    struct imaging_fixture t; imaging_init(&t,0);
    CHECK(!cp_imaging_bind(&t.f.state,CP_IMAGING_DISABLED));
    CHECK(cp_imaging_bind(NULL,CP_IMAGING_PROFILE)==CP_BAD);
    CHECK(cp_imaging_bind(&t.f.state,NULL)==CP_BAD);
    CHECK(cp_imaging_bind(&t.f.state,"virtual-imaging")==CP_BAD);
    CHECK(!cp_endpoint_supported(&t.f.state,CP_IMAGING_QID));
    void *body=imaging_request(&t.f,0x40b8,0,0);
    CHECK(imaging_send(&t,0,body)==CP_BAD && !t.f.state.quarantined);
    CHECK(!t.infos && !t.releases && !t.f.state.owner_bound && packet(&t.f,body)->alive);
    CHECK(t.f.state.first_outside.request_pointer==(cp_u64)(unsigned long)body);
    CHECK(cp_imaging_bind(&t.f.state,CP_IMAGING_PROFILE)==CP_BAD);
    stage(&t.f,4); CHECK(t.f.state.phase==CP_ENABLED); done(&t.f);
    imaging_init(&t,1);
    CHECK(cp_endpoint_supported(&t.f.state,CP_IMAGING_QID));
    CHECK(cp_imaging_bind(&t.f.state,CP_IMAGING_PROFILE)==CP_BAD);
    CHECK(cp_imaging_bind(&t.f.state,CP_IMAGING_DISABLED)==CP_BAD);
    done(&t.f);
}
static void imaging_invalid(void)
{
    for (unsigned n=0;n<38;n++) {
        struct imaging_fixture t; imaging_init(&t,1);
        void *body=imaging_request(&t.f,0x40af,1,0);
        unsigned char *p=body;
        int sync=0;
        switch (n) {
        case 0:p32(p-8,11);break; case 1:p32(p-8,13);break;
        case 2:p[0]=6;break; case 3:p[1]=1;break;
        case 4:p32(p-12,CP_IMAGING_SOURCE+1);break;
        case 5:p16(p+2,0x40b9);break; case 6:p32(p+4,1);break;
        case 7:p[8]=2;break; case 8:p[8]=255;break;
        case 9:p[9]=1;break; case 10:p[10]=1;break; case 11:p[11]=1;break;
        case 12:sync=1;break; case 13:t.f.actor.is_im=0;break;
        case 14:t.f.actor.tgid++;break; case 15:t.f.state.lease.generation++;break;
        case 16:t.f.state.instance_generation++;break;
        case 17:t.f.state.imaging.owner=NULL;break; case 18:t.f.state.phase=CP_UNBOUND;break;
        case 19:t.f.state.requests=(cp_u64)-1;break;
        case 20:t.f.state.request_frees=(cp_u64)-1;break;
        case 21:t.f.state.imaging.word40af.revision=(cp_u64)-1;break;
        case 22:t.f.state.imaging.dirty_revision=(cp_u64)-1;break;
        case 23:t.f.state.imaging.accepted=(cp_u64)-1;break;
        case 24:t.f.state.imaging.handler_effects=(cp_u64)-1;break;
        case 25:t.f.state.imaging.readbacks=(cp_u64)-2;break;
        case 26:t.f.state.pending=1;break; case 27:t.f.state.quarantined=1;break;
        case 28:t.transport.release=NULL;break; case 29:t.transport.interrupted=NULL;break;
        case 30:t.transport.message_info=NULL;break;
        case 31:p16(p+2,0x40b8);p[8]=1;break;
        case 32:p16(p+2,0x402a);p[8]=2;break;
        case 33:t.f.state.imaging.common_dirty=2;break;
        case 34:t.f.state.imaging.dirty_pending=1;break;
        case 35:t.f.state.rejected=(cp_u64)-1;break;
        case 36:t.f.state.failures=(cp_u64)-1;break;
        case 37:t.f.state.caller_retained=(cp_u64)-1;break;
        }
        unsigned char raw[12]; memcpy(raw,body,12);
        struct cp_imaging_state before=t.f.state.imaging;
        { int rc=imaging_send(&t,sync,body);
          if(rc==0 || !t.f.state.quarantined) fprintf(stderr,"imaging_invalid n=%u rc=%d quar=%d err=%d\n",n,rc,t.f.state.quarantined,t.f.state.last.error);
          CHECK(rc!=0 && t.f.state.quarantined); }
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)) && !memcmp(raw,body,12));
        CHECK(t.f.state.last.request_owner==CP_OWNER_CALLER && packet(&t.f,body)->alive);
        CHECK(!t.releases && !t.infos && !t.f.allocations && !t.f.sends && !t.f.reads && !t.f.writes);
        if (n==19) CHECK(t.f.state.requests==(cp_u64)-1);
        if (n==35) CHECK(t.f.state.rejected==(cp_u64)-1);
        if (n==36) CHECK(t.f.state.failures==(cp_u64)-1);
        if (n==37) CHECK(t.f.state.caller_retained==(cp_u64)-1);
        done(&t.f);
    }
    for (unsigned n=0;n<6;n++) {
        struct imaging_fixture t; imaging_init(&t,1);
        CHECK(!imaging_send(&t,0,imaging_request(&t.f,0x40b8,0,0)));
        switch (n) {
        case 0:t.f.actor.tgid++;break; case 1:t.f.actor.start_time++;break;
        case 2:t.f.actor.start_boottime++;break; case 3:t.f.actor.self_exec_id++;break;
        case 4:t.f.actor.leader_cookie++;break; case 5:t.f.actor.mm_cookie++;break;
        }
        CHECK(imaging_send(&t,0,imaging_request(&t.f,0x402a,1,0x55667788))==CP_BAD);
        CHECK(t.releases==1 && !t.f.state.imaging.word402a.known && t.f.state.imaging.dirty_revision==1);
        done(&t.f);
    }
}
static void imaging_401c_invalid(void)
{
    for (unsigned n=0;n<63;n++) {
        struct imaging_fixture t; imaging_init(&t,1);
        unsigned char *body=n==35 ? imaging_request(&t.f,0x401c,0,0x80000003u) :
                                   imaging_request401c(&t.f,0x80000003u);
        int sync=0;
        if (n<16) body[8+n]=1;
        else if (n<22) t.f.state.imaging.block401c.fields[n-16].revision=(cp_u64)-1;
        else if (n<28) t.f.state.imaging.block401c.fields[n-22].known=2;
        else switch (n) {
        case 28:p32(body-8,23);break; case 29:p32(body-8,25);break;
        case 30:p32(body-12,CP_IMAGING_SOURCE+1);break;
        case 31:body[0]=6;break; case 32:body[1]=1;break;
        case 33:p16(body+2,0x401d);break; case 34:p16(body+2,0x40af);break;
        case 35:break;
        case 36:t.f.state.imaging.block401c.revision=(cp_u64)-1;break;
        case 37:t.f.state.imaging.block401c.known=2;break;
        case 38:t.f.state.imaging.block401c.post_handler_event_pending=2;break;
        case 39:t.f.state.imaging.block401c.accumulator.known=2;break;
        case 40:t.f.state.imaging.common_dirty=2;break;
        case 41:t.f.state.imaging.dirty_pending=1;break;
        case 42:t.f.state.imaging.readbacks=(cp_u64)-2;break;
        case 43:t.f.state.imaging.dirty_revision=(cp_u64)-1;break;
        case 44:t.f.state.imaging.accepted=(cp_u64)-1;break;
        case 45:t.f.state.imaging.handler_effects=(cp_u64)-1;break;
        case 46:t.f.state.requests=(cp_u64)-1;break;
        case 47:t.f.state.request_frees=(cp_u64)-1;break;
        case 48:t.f.state.rejected=(cp_u64)-1;break;
        case 49:t.f.state.failures=(cp_u64)-1;break;
        case 50:t.f.state.caller_retained=(cp_u64)-1;break;
        case 51:t.f.actor.is_im=0;break; case 52:t.f.actor.tgid++;break;
        case 53:t.f.state.lease.generation++;break;
        case 54:t.f.state.instance_generation++;break;
        case 55:t.f.state.imaging.owner=NULL;break;
        case 56:sync=1;break;
        case 57:t.f.state.pending=1;break; case 58:t.f.state.quarantined=1;break;
        case 59:t.transport.release=NULL;break; case 60:t.transport.interrupted=NULL;break;
        case 61:t.transport.message_info=NULL;break; case 62:t.f.state.phase=CP_UNBOUND;break;
        }
        struct cp_imaging_state before=t.f.state.imaging;
        unsigned actual_bytes=packet(&t.f,body)->bytes;
        unsigned char raw[24]; memcpy(raw,body,actual_bytes);
        CHECK(imaging_send(&t,sync,body)!=0 && t.f.state.quarantined);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)) && !memcmp(raw,body,actual_bytes));
        /* Imaging records the whole body when the reported size fits the 40B record buffer. */
        { unsigned hdr=word((unsigned char *)body-8);
          unsigned expect=(hdr>0 && hdr<=40)?hdr:8u;
          /* A deliberately corrupted header may claim more than the fixture allocated. */
          unsigned cmp=expect<actual_bytes?expect:actual_bytes;
          CHECK(t.f.state.last.raw_bytes==expect && cmp<=sizeof(raw) &&
                !memcmp(t.f.state.last.raw,raw,cmp)); }
        CHECK(t.f.state.last.request_owner==CP_OWNER_CALLER && packet(&t.f,body)->alive);
        CHECK(!t.infos && !t.releases && !t.f.allocations && !t.f.sends && !t.f.queue_checks);
        CHECK(!t.f.reads && !t.f.writes);
        done(&t.f);
    }
    struct imaging_fixture t; imaging_init(&t,1);
    void *body=imaging_request401c(&t.f,0x80000003u);
    memcpy(t.f.state.last.raw,body,24);
    void *alias=t.f.state.last.raw;
    struct cp_imaging_state before=t.f.state.imaging;
    CHECK(cp_dispatch(&t.f.state,&t.f.actor,0,CP_IMAGING_QID,CP_IMAGING_SOURCE,alias,24,&t.transport,&t)==CP_BAD);
    CHECK(!t.infos && !t.releases && !memcmp(&before,&t.f.state.imaging,sizeof(before)));
    done(&t.f);
}
static void imaging_failures(void)
{
    for (unsigned block=0;block<2;block++) for (unsigned n=0;n<(block ? 59u : 14u);n++) {
        struct imaging_fixture t; imaging_init(&t,1);
        CHECK(!imaging_send(&t,0,imaging_request(&t.f,0x40b8,0,0)));
        if (block) {
            t.f.state.imaging.block401c.accumulator.raw=0xaabbccddu;
            memset(t.f.state.imaging.block401c.raw,0xff,16);
            for (unsigned i=0;i<6;i++) t.f.state.imaging.block401c.fields[i].raw=0xffffff00u+i;
        }
        struct cp_imaging_state before=t.f.state.imaging;
        t.interrupts=t.infos=t.releases=0;
        void *body=block ? imaging_request401c(&t.f,0x80000003u) : imaging_request(&t.f,0x40af,1,0);
        switch(n) {
        case 0:case 1:case 2:t.metadata_fault=(int)n+1;break;
        case 3:t.f.fail_request_free=1;break;
        case 4:t.interrupt_at=1;break; case 5:t.interrupt_at=2;break;
        case 6:t.interrupt_at=3;break; case 7:t.interrupt_at=99;break;
        case 8:t.reenter_at=2;break; case 9:t.reenter_at=3;t.nested_qid=CP_QID;break;
        case 10:t.corrupt_at=2;break; case 11:t.corrupt_at=3;break;
        case 12:t.corrupt_at=1;break; case 13:t.reenter_at=99;break;
        case 14:case 15:case 16:t.metadata_fault=(int)n-13;t.metadata_at=2;break;
        case 55:t.corrupt_at=2;t.corrupt_field=7;break;
        case 56:t.corrupt_at=3;t.corrupt_field=8;break;
        case 57:t.rebind_at=2;break; case 58:t.rebind_at=3;break;
        default:
            if (n>=17 && n<=48) {
                t.mutate_body=body;t.mutate_byte=8+(n-17)/2;t.mutate_at=(n-17)%2 ? 3 : 1;
            } else if (n>=49 && n<=54) { t.corrupt_at=2;t.corrupt_field=n-48; }
            break;
        }
        unsigned char raw[24]; memcpy(raw,body,block ? 24u : 12u);
        struct packet *owned=packet(&t.f,body);
        CHECK(imaging_send(&t,0,body)!=0 && t.f.state.quarantined && !t.f.state.pending);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)));
        CHECK(t.f.state.last.published==0 && !t.f.state.last.reply_pointer);
        CHECK(t.f.state.last.command==(block ? 0x401cu : 0x40afu) &&
              t.f.state.last.raw_bytes==(block ? 24u : 12u) &&
              !memcmp(t.f.state.last.raw,raw,block ? 24u : 12u));
        if (n==3) {
            CHECK(t.releases==1 && t.f.state.last.request_owner==CP_OWNER_UNCERTAIN);
            CHECK(t.f.state.last.request_free_rc==-76 && t.f.state.request_frees==1);
            CHECK(!t.f.state.caller_retained && owned->alive && packet(&t.f,body)->alive);
        } else if (n==7 || n==13) {
            CHECK(t.releases==1 && t.f.state.last.request_owner==CP_OWNER_FREED);
            CHECK(t.f.state.last.request_free_rc==0 && t.f.state.request_frees==2 && !owned->alive);
            CHECK(t.f.state.caller_retained==(n==13 ? 1u : 0u));
        } else {
            CHECK(!t.releases && t.f.state.last.request_owner==CP_OWNER_CALLER);
            CHECK(t.f.state.last.request_free_rc==CP_NOT_CALLED && packet(&t.f,body)->alive);
        }
        if (n>=3) CHECK(t.f.state.last.rollback_rc==0 || n==4);
        if (n==8 || n==9 || n==13) {
            CHECK(t.f.state.first_failure.request_pointer==(cp_u64)(unsigned long)t.f.nested_request);
            CHECK(t.f.state.first_failure.error==CP_BUSY && packet(&t.f,t.f.nested_request)->alive);
        }
        struct cp_record first=t.f.state.first_failure;
        void *retry=imaging_request(&t.f,0x402a,0,0xffffffffu);
        unsigned releases=t.releases;
        CHECK(imaging_send(&t,0,retry)==CP_QUARANTINED && t.releases==releases);
        CHECK(!memcmp(&first,&t.f.state.first_failure,sizeof(first)) && packet(&t.f,retry)->alive);
        imaging_no_bus_work(&t); done(&t.f);
    }
}
static void *imaging_thread(void *c)
{
    struct imaging_fixture *t=c;
    return (void *)(unsigned long)imaging_send(t,0,imaging_request(&t->f,0x402a,1,0xdeadbeefu));
}
static void imaging_actors_and_mix(void)
{
    struct imaging_fixture t; pthread_t thread; void *result;
    imaging_init(&t,1);
    CHECK(!imaging_send(&t,0,imaging_request(&t.f,0x40b8,0,0)));
    CHECK(!pthread_create(&thread,NULL,imaging_thread,&t));
    CHECK(!pthread_join(thread,&result) && result==NULL);
    for (unsigned block=0;block<2;block++) {
        pid_t pid=fork(); CHECK(pid>=0);
        if (!pid) {
            /* Even a copied old actor is not the currently running owner process. */
            void *body=block ? imaging_request401c(&t.f,0x80000003u) : imaging_request(&t.f,0x40af,1,0);
            _exit(imaging_send(&t,0,body)==CP_BAD && t.releases==2 ? 0 : 1);
        }
        int status; CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0);
    }
    CHECK(!t.f.state.quarantined && t.releases==2); done(&t.f);
    imaging_init(&t,0); hdmi_enable(&t.f); audio_enable(&t.f);
    CHECK(!cp_display_bind(&t.f.state,CP_DISPLAY_PROFILE));
    struct cp_mp_state *mp=calloc(1,sizeof(*mp)); CHECK(mp!=NULL);
    CHECK(!cp_mp_create(&t.f.state,mp,MPS_SPARSE_PROFILE,0,&t.transport,&t));
    CHECK(!cp_imaging_bind(&t.f.state,CP_IMAGING_PROFILE));
    stage(&t.f,4);
    control_set(&t.f,CP_HDMI_QID,1,0x81cf6147,0);
    struct da_lease audio=dmm_set(&t.f,0x20,0,0x81cf6147);
    struct cp_hdmi_model hdmi=t.f.state.hdmi;
    struct cp_dmm_state dmm=t.f.state.audio;
    struct cp_cec_state cec=t.f.state.cec;
    struct cp_mp_state *mp_before=malloc(sizeof(*mp)); CHECK(mp_before!=NULL); *mp_before=*mp;
    struct cp_resource lease=t.f.state.lease;
    unsigned char table[CP_TABLE_BYTES]; memcpy(table,t.f.alias+t.f.offset,sizeof(table));
    unsigned reads=t.f.reads,writes=t.f.writes,allocations=t.f.allocations,sends=t.f.sends;
    for (unsigned n=0;n<4;n++) {
        CHECK(!imaging_send(&t,0,n==3 ? imaging_request401c(&t.f,0x80000003u) :
            imaging_request(&t.f,n==0 ? 0x40b8 : n==1 ? 0x402a : 0x40af,n ? 1 : 0,n==1 ? 0x98765432 : 0)));
        CHECK(!memcmp(&hdmi,&t.f.state.hdmi,sizeof(hdmi)) && !memcmp(&dmm,&t.f.state.audio,sizeof(dmm)) &&
              !memcmp(&cec,&t.f.state.cec,sizeof(cec)));
        CHECK(!memcmp(mp_before,mp,sizeof(*mp)) && !memcmp(&lease,&t.f.state.lease,sizeof(lease)));
        CHECK(!memcmp(table,t.f.alias+t.f.offset,sizeof(table)) && t.f.state.phase==CP_ENABLED);
        CHECK(reads==t.f.reads && writes==t.f.writes && allocations==t.f.allocations && sends==t.f.sends);
    }
    struct cp_imaging_state imaging=t.f.state.imaging;
    CHECK(dmm_set(&t.f,0x2a,audio.handle,0x82826147).serial==audio.serial);
    control_set(&t.f,CP_ADF_QID,1,0x81cf6147,0);
    CHECK(!memcmp(&imaging,&t.f.state.imaging,sizeof(imaging)) && t.f.state.imaging.dirty_pending==1);
    free(mp_before); t.f.state.mp=NULL; free(mp); done(&t.f);
}
static void prepare_unavailable_cases(void)
{
    static const unsigned commands[]={0x302c,0x4073,0x4173,0x4173,0x402d,0x4014,0x4057,0x40c8,0x409d,0x4000,
                                      0x3000,0x3001,0x3003,0x3006,0x3007,0x3012,0x3030,0x4073};
    for (unsigned command_case=0;command_case<18;command_case++) for (unsigned fault=0;fault<18;fault++) {
        struct imaging_fixture t; imaging_init(&t,1); t.transport.release=release;
        stage(&t.f,4);
        struct cp_imaging_state before=t.f.state.imaging;
        struct cp_hdmi_model hdmi=t.f.state.hdmi;
        unsigned command=commands[command_case], bytes=cp_imaging_unavailable_bytes(command);
        unsigned char *body=message(&t.f,CP_IMAGING_QID,bytes,CP_IMAGING_SOURCE);
        body[0]=command<0x4000 ? 0 : 5;
        p16(body+2,command);p32(body+4,0x8000002e);
        if(command_case==3 || command_case==17)body[8]=1;
        if(command_case>=4 && command_case!=17)for(unsigned i=8;i<bytes;i++)body[i]=(unsigned char)(i*37+9);
        unsigned char input[332];memcpy(input,body,bytes);
        if(fault==1)body[1]=1;
        if(fault==2)body[0]^=5;
        if(fault==3)p32(body-12,CP_IMAGING_SOURCE+1);
        if(fault==4)t.f.actor.start_time++;
        if(fault==6){t.f.bad_queue=(int)t.f.queue_checks+1;t.f.bad_queue_field=1;}
        if(fault==7)t.f.fail_allocate=1;
        if(fault==8)t.f.fail_send=1;
        if(fault==9)t.f.fail_request_free=1;
        if(fault==10){t.f.fail_send=1;t.f.fail_reply_free=1;}
        if(fault==11)t.metadata_fault=2;
        if(fault==12)t.reenter_at=1;
        if(fault==13)t.rebind_at=1;
        if(fault==14){t.metadata_fault=2;t.metadata_at=2;}
        if(fault==15){t.mutate_at=2;t.mutate_body=body;t.mutate_byte=bytes-1;}
        if(fault==16){t.f.bad_queue=(int)t.f.queue_checks+1;t.f.bad_queue_field=0;}
        if(fault==17){t.f.bad_queue=(int)t.f.queue_checks+1;t.f.bad_queue_field=4;}
        int rc=imaging_send(&t,fault==5,body);
        CHECK(fault && fault!=16 ? rc!=0 : rc==0);
        CHECK(!memcmp(&hdmi,&t.f.state.hdmi,sizeof hdmi));
        CHECK(t.f.state.imaging.accepted==before.accepted &&
              t.f.state.imaging.handler_effects==before.handler_effects);
        if(!fault || fault==9 || fault==16) {
            struct packet *p=packet(&t.f,t.f.enqueued);
            unsigned char expected[16]={1,0,0,0,0x2e,0,0,0x80,1,0xf0,0,0};
            unsigned reply_bytes=command==0x3003 ? 16u:12u;
            p16(expected+2,command);
            CHECK(p->alive && p->queued && p->qid==CP_IMAGING_SOURCE && p->bytes==reply_bytes);
            CHECK(!memcmp(t.f.enqueued,expected,reply_bytes) && word((unsigned char *)t.f.enqueued-12)==CP_IMAGING_QID);
            CHECK(t.f.state.last.published && t.f.state.last.reply_owner==CP_OWNER_AP_QUEUE);
            CHECK(t.f.state.unavailable_wire_bytes==bytes && !memcmp(t.f.state.unavailable_wire,input,bytes));
            CHECK(t.f.state.imaging.unavailable_prepares==(command<0x4000 ? 1U:0U) &&
                  t.f.state.imaging.unavailable_controls==(command<0x4000 ? 0U:1U) &&
                  t.f.state.imaging.last_unavailable_cookie==0x8000002e);
            if(!fault || fault==16)CHECK(t.f.state.last.request_owner==CP_OWNER_FREED && t.f.state.phase==CP_ENABLED && !t.f.state.quarantined);
            else CHECK(t.f.state.last.request_owner==CP_OWNER_PROVIDER && t.f.state.quarantined);
            p->queued=0;void *reply=t.f.enqueued;t.f.enqueued=NULL;
            CHECK(!release(&t.f,CP_IMAGING_SOURCE,reply));t.f.receiver_frees++;
        } else CHECK(!t.f.state.imaging.unavailable_prepares && !t.f.state.imaging.unavailable_controls && !t.f.enqueued);
        done(&t.f);
    }
}
static void bulk4063_cases(void)
{
    for (unsigned fault=0;fault<20;fault++) {
        struct imaging_fixture t;imaging_init(&t,1);stage(&t.f,4);
        unsigned length=fault==1 ? 2699 : fault==2 ? 2701 : 2700;
        unsigned char *body=message(&t.f,CP_IMAGING_QID,length,CP_IMAGING_SOURCE);
        for (unsigned i=0;i<length;i++)body[i]=(unsigned char)(i*37+0x53);
        body[0]=5;body[1]=0;p16(body+2,0x4063);p32(body+4,0x80000031);
        unsigned char expected[2700];memcpy(expected,body,length<2700 ? length:2700);
        struct cp_imaging_state before=t.f.state.imaging;
        unsigned allocs=t.f.allocations,sends=t.f.sends,queues=t.f.queue_checks,publishes=t.f.publishes;
        if(fault==3)body[0]=0;
        if(fault==4)p32(body-12,CP_IMAGING_SOURCE+1);
        if(fault==5)t.f.actor.start_time++;
        if(fault==6)t.metadata_fault=2;
        if(fault==7){t.mutate_at=2;t.mutate_body=body;t.mutate_byte=2699;}
        if(fault==8)t.rebind_at=2;
        if(fault==9)t.f.fail_request_free=1;
        if(fault==10)t.interrupt_at=99;
        if(fault==11){t.corrupt_at=3;t.corrupt_field=9;}
        if(fault==12)t.reenter_at=1;
        if(fault==13)t.f.state.request_frees=(cp_u64)-1;
        if(fault==14)t.f.state.bulk4063.wire[0]=1;
        if(fault==15)t.f.state.bulk4063.queued=1;
        if(fault==17)t.f.state.owner_bound=0;
        if(fault==18)t.f.state.bulk4063.owner=NULL;
        if(fault==19)t.f.state.bulk4063.generation++;
        int rc=imaging_send(&t,fault==16,body);
        CHECK(fault ? rc!=0 : rc==0);
        CHECK(t.f.allocations==allocs && t.f.sends==sends && t.f.queue_checks==queues &&
              t.f.publishes==publishes && !t.f.enqueued && !t.f.state.last.published);
        if(fault!=8)CHECK(!memcmp(&before,&t.f.state.imaging,sizeof before));
        if(!fault) {
            CHECK(t.f.state.bulk4063.queued==1 && !t.f.state.bulk4063.uncertain &&
                  t.f.state.bulk4063.bytes==2700 && t.f.state.bulk4063.submitted==1 &&
                  t.f.state.bulk4063.readback_bytes==5400);
            CHECK(!memcmp(t.f.state.bulk4063.wire,expected,2700) && !memcmp(t.f.state.bulk4063.verified,expected,2700));
            CHECK(t.f.state.last.request_owner==CP_OWNER_FREED && !t.f.state.quarantined);
            body=message(&t.f,CP_IMAGING_QID,2700,CP_IMAGING_SOURCE);memcpy(body,expected,2700);
            CHECK(imaging_send(&t,0,body)==CP_BUSY && t.f.state.bulk4063.queued==1 &&
                  !memcmp(t.f.state.bulk4063.wire,expected,2700));
        } else if(fault==9 || fault==10 || fault==11) {
            CHECK(t.f.state.bulk4063.uncertain==1 && t.f.state.bulk4063.bytes==2700 &&
                  !t.f.state.bulk4063.submitted && !t.f.state.bulk4063.queued);
        } else if(fault!=14 && fault!=15) {
            CHECK(!t.f.state.bulk4063.queued && !t.f.state.bulk4063.uncertain && !t.f.state.bulk4063.bytes);
            for(unsigned i=0;i<2700;i++)CHECK(!t.f.state.bulk4063.wire[i] && !t.f.state.bulk4063.verified[i]);
        }
        done(&t.f);
    }
}
static void policy416f_cases(void)
{
    for(unsigned prior=0;prior<3;prior++)for(unsigned first=0;first<2;first++)for(unsigned second=0;second<2;second++) {
        struct imaging_fixture t;imaging_init(&t,1);stage(&t.f,4);
        t.f.state.imaging.policy416f.enabled=0xa5;
        t.f.state.imaging.policy416f.mode=prior ? (unsigned char)(prior-1):0xa5;
        t.f.state.imaging.policy416f.mode_known=prior!=0;
        unsigned old=t.f.state.imaging.policy416f.mode;
        unsigned char *body=imaging_request(&t.f,0x416f,first,0x80000031);body[9]=(unsigned char)second;
        unsigned allocs=t.f.allocations,sends=t.f.sends;
        CHECK(!imaging_send(&t,0,body));
        CHECK(t.f.state.imaging.policy416f.enabled==first && t.f.state.imaging.policy416f.enabled_known==1);
        CHECK(t.f.state.imaging.policy416f.mode==((first || second) ? second:old));
        CHECK(t.f.state.imaging.policy416f.mode_known==((first || second) ? 1U:prior!=0));
        CHECK(t.f.state.imaging.policy416f.revision==1 && t.f.state.imaging.common_dirty==1 &&
              t.f.state.imaging.dirty_pending==1 && t.f.state.last.readback_rc==0);
        CHECK(t.f.allocations==allocs && t.f.sends==sends && !t.f.enqueued && t.f.state.last.request_owner==CP_OWNER_FREED);
        done(&t.f);
    }
    for(unsigned fault=0;fault<9;fault++) {
        struct imaging_fixture t;imaging_init(&t,1);stage(&t.f,4);
        unsigned char *body=imaging_request(&t.f,0x416f,1,0x80000031);body[9]=1;
        struct cp_imaging_state before=t.f.state.imaging;
        if(fault<4)body[8+fault]=fault<2 ? 2:1;
        if(fault==4)t.metadata_fault=2;
        if(fault==5){t.mutate_at=2;t.mutate_body=body;t.mutate_byte=9;}
        if(fault==6)t.f.fail_request_free=1;
        if(fault==7)t.interrupt_at=99;
        if(fault==8){t.corrupt_at=3;t.corrupt_field=10;}
        CHECK(imaging_send(&t,0,body)!=0);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof before) && !t.f.enqueued);
        done(&t.f);
    }
}
static void unavailable_boolean_domains(void)
{
    for(unsigned command_case=0;command_case<2;command_case++)for(unsigned bad=0;bad<3;bad++) {
        struct imaging_fixture t;imaging_init(&t,1);stage(&t.f,4);
        unsigned char *body=imaging_request(&t.f,command_case ? 0x4173:0x4073,bad==0 ? 2:bad==1 ? 255:1,0x80000031);
        if(bad==2)body[9]=1;
        CHECK(imaging_send(&t,0,body)==CP_BAD && !t.f.state.last.published &&
              !t.f.state.imaging.unavailable_controls && !t.f.enqueued);
        done(&t.f);
    }
}
static void imaging_cases(void)
{
    unavailable_boolean_domains();policy416f_cases();bulk4063_cases();prepare_unavailable_cases();
    bulk4139_cases();face_detection_override_cases();
    imaging_profiles(); imaging_normal(); imaging_401c_normal(); imaging_invalid(); imaging_401c_invalid();
    imaging_failures(); imaging_actors_and_mix();
}
