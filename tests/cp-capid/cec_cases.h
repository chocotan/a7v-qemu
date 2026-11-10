/* SPDX-License-Identifier: GPL-2.0-only */
/* Included by test_service.c: genuine owned packets and the existing shared lease fixture. */
struct cec_fixture {
    struct fixture f;
    struct cp_ops transport;
    unsigned infos, interrupts, releases, info_at, interrupt_at, corrupt_at, reenter_at;
    int metadata_fault, corrupt_kind, allocate_fault, send_action, late_interrupt, reenter_release;
    void *request_body;
    cp_u32 nested_qid;
    struct cp_cec_control copied_control;
};
static void *cec_request(struct fixture *f, unsigned value, cp_u32 source)
{
    unsigned char *p=message(f,CP_CEC_QID,12,source);
    p16(p+2,0x0101); p16(p+4,12); p16(p+6,1); p[8]=(unsigned char)value;
    return p;
}
static int cec_send(struct cec_fixture *t, int sync, void *body)
{
    t->request_body=body;
    return cp_dispatch(&t->f.state,&t->f.actor,sync,CP_CEC_QID,
        word((unsigned char *)body-12),body,(int)word((unsigned char *)body-8),&t->transport,t);
}
static void cec_nested(struct cec_fixture *t)
{
    struct fixture *f=&t->f;
    struct cp_record outer=f->state.last;
    cp_u32 qid=t->nested_qid ? t->nested_qid : CP_CEC_QID;
    f->nested_request=qid==CP_QID ? request(f,0x1000) : cec_request(f,0,0x81cf614b);
    CHECK(cp_dispatch(&f->state,&f->actor,0,qid,qid==CP_QID ? 0x80306abc : 0x81cf614b,
        f->nested_request,qid==CP_QID ? 24 : 12,&t->transport,t)==CP_BUSY);
    CHECK(f->state.pending==1 && packet(f,f->nested_request)->alive);
    CHECK(f->state.first_failure.request_pointer==(cp_u64)(unsigned long)f->nested_request);
    CHECK(f->state.first_failure.error==CP_BUSY);
    CHECK(!outer.sequence || outer.request_pointer!=f->state.first_failure.request_pointer);
}
static int cec_info(void *c,void *body,cp_u32 *source,int *bytes)
{
    struct cec_fixture *t=c;
    struct packet *p=packet(&t->f,body);
    t->infos++;
    CHECK(p->alive && !p->queued && ((unsigned char *)body)[-14]==1);
    *source=word((unsigned char *)body-12); *bytes=(int)word((unsigned char *)body-8);
    if (t->info_at && t->infos==t->info_at) switch(t->metadata_fault) {
    case 1:return -91;
    case 2:(*source)++;break;
    case 3:(*bytes)--;break;
    case 4:((unsigned char *)t->request_body)[8]^=1;break;
    }
    return 0;
}
static int cec_interrupt(void *c)
{
    struct cec_fixture *t=c;
    t->interrupts++;
    if (t->corrupt_at==t->interrupts) switch(t->corrupt_kind) {
    case 0:t->f.state.cec.control.power^=1;break;
    case 1:t->f.state.cec.desired_power^=1;break;
    case 2:t->f.state.cec.applied_power^=1;break;
    case 3:t->f.state.cec.logical_state=CP_CEC_OFF;break;
    case 4:p32((unsigned char *)t->request_body-12,0x81cf614c);break;
    case 5:((unsigned char *)t->request_body)[9]=1;break;
    case 6:t->f.actor.self_exec_id++;break;
    }
    if (t->reenter_at==t->interrupts) cec_nested(t);
    if (t->interrupt_at==t->interrupts) return -92;
    return t->late_interrupt ? t->late_interrupt : (int)t->f.state.quarantined;
}
static int cec_allocate(void *c,cp_u32 qid,void **out,unsigned bytes)
{
    struct cec_fixture *t=c;
    if (t->allocate_fault) {
        t->f.allocations++;
        if (t->allocate_fault==1) *out=t->request_body;
        if (t->allocate_fault==2) *out=&t->f.state.cec.control;
        if (t->allocate_fault==3) *out=message(&t->f,qid,bytes,0);
        if (t->allocate_fault==4) *out=message(&t->f,qid,8,0);
        return t->allocate_fault==3 ? -94 : 0;
    }
    return allocate(c,qid,out,bytes);
}
static int cec_enqueue(void *c,cp_u32 qid,void *body)
{
    struct cec_fixture *t=c;
    int rc=enqueue(c,qid,body);
    if (!rc && t->send_action==1) t->late_interrupt=-96;
    if (!rc && t->send_action==2) cec_nested(t);
    if (!rc && t->send_action==3) t->f.state.cec.control.power^=1;
    return rc;
}
static int cec_release(void *c,cp_u32 qid,void *body)
{
    struct cec_fixture *t=c;
    t->releases++;
    CHECK(t->f.state.pending==1);
    int rc=release(c,qid,body);
    if (qid==CP_CEC_QID && t->reenter_release) cec_nested(t);
    if (qid==CP_CEC_QID && t->send_action==4) t->late_interrupt=-97;
    return rc;
}
static void cec_init(struct cec_fixture *t,int enabled)
{
    memset(t,0,sizeof(*t)); init(&t->f);
    t->transport=ops; t->transport.message_info=cec_info; t->transport.interrupted=cec_interrupt;
    t->transport.allocate=cec_allocate; t->transport.send=cec_enqueue; t->transport.release=cec_release;
    if (enabled) CHECK(!cp_cec_create(&t->f.state,CP_CEC_PROFILE,0));
}
static void cec_receiver(struct cec_fixture *t,unsigned expected)
{
    struct fixture *f=&t->f;
    unsigned char raw[16]={0,0,1,0x81,16,0,1,0,0,0,0,0,0,0,0,0};
    void *body=f->enqueued;
    struct packet *p=packet(f,body);
    raw[12]=(unsigned char)expected;
    CHECK(p->qid>=0x81cf6000u && p->qid<=0x81cf6fffu && p->bytes==16 && p->queued);
    CHECK(word((unsigned char *)body-12)==CP_CEC_QID && !memcmp(raw,body,16));
    CHECK(f->state.last.published && f->state.last.reply_owner==CP_OWNER_AP_QUEUE);
    p->queued=0; f->enqueued=NULL;
    CHECK(!release(f,p->qid,body)); f->receiver_frees++;
}
static void cec_isolated(const struct fixture *f,const struct cp_state *before,
                          const unsigned char table[CP_TABLE_BYTES])
{
    CHECK(!memcmp(&before->hdmi,&f->state.hdmi,sizeof(before->hdmi)));
    CHECK(!memcmp(&before->audio,&f->state.audio,sizeof(before->audio)));
    CHECK(!memcmp(&before->imaging,&f->state.imaging,sizeof(before->imaging)));
    CHECK(before->mp==f->state.mp && before->display_enabled==f->state.display_enabled);
    CHECK(!memcmp(&before->lease,&f->state.lease,sizeof(before->lease)));
    CHECK(before->phase==f->state.phase && before->lease_published==f->state.lease_published);
    CHECK(before->instance_generation==f->state.instance_generation &&
          before->producers==f->state.producers && before->borrowers==f->state.borrowers);
    CHECK(!memcmp(table,f->alias+f->offset,CP_TABLE_BYTES));
    CHECK(!f->reads && !f->writes && !f->publishes);
}
static void cec_profiles(void)
{
    struct cec_fixture t; unsigned power=99;
    cec_init(&t,0);
    CHECK(cp_cec_parameters_valid(CP_CEC_DISABLED,-1) && cp_cec_parameters_valid(CP_CEC_PROFILE,0));
    CHECK(!cp_cec_parameters_valid(NULL,0) && !cp_cec_parameters_valid("virtual-cec",0));
    CHECK(!cp_cec_parameters_valid(CP_CEC_PROFILE,-1) && !cp_cec_parameters_valid(CP_CEC_PROFILE,1));
    CHECK(!cp_cec_parameters_valid(CP_CEC_DISABLED,0));
    CHECK(cp_cec_create(NULL,CP_CEC_PROFILE,0)==CP_BAD);
    CHECK(cp_cec_create(&t.f.state,NULL,0)==CP_BAD);
    CHECK(cp_cec_create(&t.f.state,CP_CEC_PROFILE,-1)==CP_BAD);
    CHECK(cp_cec_create(&t.f.state,CP_CEC_PROFILE,1)==CP_BAD);
    CHECK(!cp_cec_create(&t.f.state,CP_CEC_DISABLED,-1));
    CHECK(!cp_endpoint_supported(&t.f.state,CP_CEC_QID) && cp_cec_get_power(&t.f.state,&power)==CP_BAD);
    CHECK(power==99 && !t.f.state.cec.enabled && !t.f.state.cec.initial_writes);
    CHECK(cec_send(&t,0,cec_request(&t.f,1,0x81cf614b))==CP_BAD && !t.f.state.quarantined);
    CHECK(!t.f.allocations && !t.infos && !t.f.state.cec.initialized);
    CHECK(cp_cec_create(&t.f.state,CP_CEC_PROFILE,0)==CP_BAD); done(&t.f);
    cec_init(&t,1);
    struct cp_cec_state before=t.f.state.cec;
    CHECK(cp_endpoint_supported(&t.f.state,CP_CEC_QID));
    CHECK(cp_cec_create(&t.f.state,CP_CEC_PROFILE,0)==CP_BAD);
    CHECK(cp_cec_create(&t.f.state,CP_CEC_DISABLED,-1)==CP_BAD);
    CHECK(!memcmp(&before,&t.f.state.cec,sizeof(before)));
    CHECK(t.f.state.instance_generation==0 && !t.f.state.requests && !t.f.state.owner_bound);
    CHECK(before.initialized==1 && before.known==1 && before.control.initialized==1);
    CHECK(before.logical_state==CP_CEC_OFF && !before.desired_power && !before.applied_power && !before.control.power);
    CHECK(before.initial_writes==1 && before.initial_readbacks==1 && !before.apply_count && !before.get_count);
    CHECK(!cp_cec_get_power(&t.f.state,&power) && power==0 && t.f.state.cec.get_count==1);
    CHECK(cp_cec_get_power(&t.f.state,NULL)==CP_BAD && cp_cec_get_power(NULL,&power)==CP_BAD);
    done(&t.f);
    for (unsigned n=0;n<8;n++) {
        cec_init(&t,0);
        switch(n) {
        case 0:t.f.state.phase=CP_UNBOUND;break; case 1:t.f.state.requests=1;break;
        case 2:t.f.state.owner_bound=1;break; case 3:t.f.state.pending=1;break;
        case 4:t.f.state.quarantined=1;break; case 5:t.f.state.lease_published=1;break;
        case 6:t.f.state.lease.generation=0;break; case 7:t.f.state.cec.control.power=1;break;
        }
        CHECK(cp_cec_create(&t.f.state,CP_CEC_PROFILE,0)==CP_BAD);
        CHECK(!t.f.state.cec.initialized && !t.f.allocations && !t.f.state.cec.initial_writes); done(&t.f);
    }
}
static void cec_normal(void)
{
    static const unsigned values[]={1,0,1,1};
    struct cec_fixture t; cec_init(&t,1);
    struct cp_state before=t.f.state;
    unsigned char table[CP_TABLE_BYTES]; memcpy(table,t.f.alias+t.f.offset,sizeof(table));
    /* CEC never needs cap-table I/O, display/audio callbacks, or MP resources. */
    t.transport.read=NULL; t.transport.write=NULL; t.transport.publish=NULL;
    t.transport.dmm_identity=NULL; t.transport.dmm_transport=NULL;
    t.transport.display_send=NULL; t.transport.display_sync_send=NULL;
    for (unsigned n=0;n<4;n++) {
        unsigned value=99;
        void *body=cec_request(&t.f,values[n],n==1 ? 0x81cf6000 : n==2 ? 0x81cf6fff : 0x81cf614b);
        CHECK(!cec_send(&t,0,body));
        struct cp_cec_state *m=&t.f.state.cec;
        CHECK(m->control.power==values[n] && m->applied_power==values[n] && m->desired_power==values[n]);
        CHECK(m->logical_state==(values[n] ? CP_CEC_ON : CP_CEC_OFF));
        CHECK(m->apply_count==n+1 && m->control_readbacks==n+1 && m->commits==n+1 && !m->rollbacks);
        CHECK(m->get_count==3*n+2 && !cp_cec_get_power(&t.f.state,&value) && value==values[n]);
        CHECK(m->initial_writes==1 && m->initial_readbacks==1);
        CHECK(t.f.state.last.command==0x0101 && t.f.state.last.raw_bytes==12 && t.f.state.last.raw[8]==values[n]);
        CHECK(t.f.state.last.request_owner==CP_OWNER_FREED && t.f.state.last.request_free_rc==0);
        CHECK(t.f.state.last.setter_rc==0 && t.f.state.last.readback_rc==0 && t.f.state.last.cec_metadata_rc==0);
        CHECK(t.f.state.last.reply_bytes==16 && t.f.state.last.reply_pointer!=(cp_u64)(unsigned long)body);
        CHECK(t.f.state.owner_bound && cp_actor_equal(&t.f.actor,&t.f.state.owner));
        cec_receiver(&t,values[n]); CHECK(t.f.receiver_frees==n+1 && t.f.state.request_frees==n+1);
        cec_isolated(&t.f,&before,table);
    }
    done(&t.f);
}
static void cec_invalid(void)
{
    for (unsigned n=0;n<59;n++) {
        struct cec_fixture t; cec_init(&t,1);
        unsigned char *body=cec_request(&t.f,1,0x81cf614b);
        struct cp_cec_state *m=&t.f.state.cec;
        int sync=0;
        switch(n) {
        case 0:p32(body-8,11);break; case 1:p32(body-8,13);break;
        case 2:body[0]=1;break; case 3:body[1]=1;break;
        case 4:p16(body+2,0x0201);break; case 5:p16(body+2,0x8101);break;
        case 6:p16(body+2,0x0102);break; case 7:p16(body+4,16);break;
        case 8:p16(body+6,0);break; case 9:body[8]=2;break; case 10:body[8]=255;break;
        case 11:body[9]=1;break; case 12:body[10]=1;break; case 13:body[11]=1;break;
        case 14:p32(body-12,0x81cf5fff);break; case 15:p32(body-12,0x81cf7000);break;
        case 16:sync=1;break; case 17:t.f.actor.is_im=0;break; case 18:t.f.actor.tgid++;break;
        case 19:t.f.state.phase=CP_UNBOUND;break; case 20:t.f.state.lease.generation++;break;
        case 21:t.f.state.instance_generation++;break; case 22:m->owner=NULL;break;
        case 23:m->generation++;break; case 24:m->instance_generation++;break;
        case 25:m->initialized=0;break; case 26:m->suspended=1;break; case 27:m->status=-1;break;
        case 28:m->known=0;break; case 29:m->logical_state=(enum cp_cec_logical_state)2;break;
        case 30:m->desired_power=1;break; case 31:m->applied_power=1;break;
        case 32:m->control.power=1;break; case 33:m->control.power=0xffffffffu;break;
        case 34:m->control.initialized=0;break; case 35:m->control.owner=NULL;break;
        case 36:m->control.generation++;break;
        case 37:t.copied_control=m->control;m->controller=&t.copied_control;break;
        case 38:t.f.state.lease.logical++;break; case 39:t.f.state.lease.physical++;break;
        case 40:t.f.state.lease.bytes--;break; case 41:m->get_count=(cp_u64)-1;break;
        case 42:m->apply_count=(cp_u64)-1;break; case 43:m->control_readbacks=(cp_u64)-1;break;
        case 44:t.f.state.replies=(cp_u64)-1;break; case 45:t.f.state.request_frees=(cp_u64)-1;break;
        case 46:t.f.state.reply_frees=(cp_u64)-1;break; case 47:t.f.state.requests=(cp_u64)-1;break;
        case 48:t.f.state.pending=1;break; case 49:t.f.state.quarantined=1;break;
        case 50:t.transport.message_info=NULL;break; case 51:t.transport.interrupted=NULL;break;
        case 52:t.transport.send=NULL;break; case 53:t.transport.release=NULL;break;
        case 54:t.transport.allocate=NULL;break; case 55:t.transport.queue=NULL;break;
        case 56:t.transport.source=NULL;break; case 57:m->commits=(cp_u64)-1;break;
        case 58:m->rollbacks=(cp_u64)-1;break;
        }
        struct cp_cec_state before=*m;
        unsigned char raw[12]; memcpy(raw,body,12);
        CHECK(cec_send(&t,sync,body)!=0 && t.f.state.quarantined);
        CHECK(!memcmp(&before,m,sizeof(before)) && !memcmp(raw,body,12));
        CHECK(t.f.state.last.request_owner==CP_OWNER_CALLER && packet(&t.f,body)->alive);
        CHECK(!t.infos && !t.releases && !t.f.allocations && !t.f.sends);
        CHECK(!t.f.reads && !t.f.writes && !t.f.publishes); done(&t.f);
    }
    for (unsigned n=0;n<7;n++) {
        struct cec_fixture t; cec_init(&t,1);
        CHECK(!cec_send(&t,0,cec_request(&t.f,1,0x81cf614b))); cec_receiver(&t,1);
        switch(n) {
        case 0:t.f.actor.tgid++;break; case 1:t.f.actor.start_time++;break;
        case 2:t.f.actor.start_boottime++;break; case 3:t.f.actor.self_exec_id++;break;
        case 4:t.f.actor.leader_cookie++;break; case 5:t.f.actor.mm_cookie++;break;
        case 6:t.f.actor.is_im=0;break;
        }
        struct cp_cec_state before=t.f.state.cec;
        CHECK(cec_send(&t,0,cec_request(&t.f,0,0x81cf614b))==CP_BAD);
        CHECK(!memcmp(&before,&t.f.state.cec,sizeof(before)) && t.f.sends==1); done(&t.f);
    }
    struct cec_fixture t; cec_init(&t,1);
    struct cp_state copy=t.f.state;
    void *body=cec_request(&t.f,1,0x81cf614b);
    CHECK(cp_dispatch(&copy,&t.f.actor,0,CP_CEC_QID,0x81cf614b,body,12,&t.transport,&t)==CP_BAD);
    CHECK(!t.f.state.quarantined && !t.f.allocations && packet(&t.f,body)->alive); done(&t.f);
}
static void cec_failures(void)
{
    for (unsigned n=0;n<38;n++) {
        struct cec_fixture t; cec_init(&t,1);
        void *body=cec_request(&t.f,1,0x81cf614b);
        switch(n) {
        case 0:case 1:case 2:t.info_at=1;t.metadata_fault=(int)n+1;break;
        case 3:t.f.fail_allocate=1;break; case 4:t.f.null_allocate=1;break;
        case 5:t.f.fail_send=1;break; case 6:t.f.fail_send=1;t.f.fail_reply_free=1;break;
        case 7:t.f.fail_request_free=1;break;
        case 8:case 9:case 10:case 11:t.f.bad_queue=1;t.f.bad_queue_field=(int)n-8;break;
        case 12:t.f.bad_queue=2;t.f.bad_queue_field=0;break;
        case 13:case 14:case 15:t.interrupt_at=n-12;break;
        case 16:case 17:case 18:case 19:t.corrupt_at=2;t.corrupt_kind=(int)n-16;break;
        case 20:t.reenter_at=2;break; case 21:t.reenter_at=2;t.nested_qid=CP_QID;break;
        case 22:t.send_action=1;break; case 23:t.send_action=2;break;
        case 24:t.send_action=4;break; case 25:t.reenter_release=1;break;
        case 26:case 27:case 28:case 29:t.allocate_fault=(int)n-25;break;
        case 30:t.corrupt_at=2;t.corrupt_kind=4;break;
        case 31:t.corrupt_at=2;t.corrupt_kind=5;break;
        case 32:t.corrupt_at=2;t.corrupt_kind=6;break;
        case 33:t.info_at=5;t.metadata_fault=1;break;
        case 34:t.info_at=5;t.metadata_fault=2;break;
        case 35:t.info_at=4;t.metadata_fault=4;break;
        case 36:t.info_at=2;t.metadata_fault=3;break;
        case 37:t.send_action=3;break;
        }
        struct cp_cec_state before=t.f.state.cec;
        CHECK(cec_send(&t,0,body)!=0 && t.f.state.quarantined && !t.f.state.pending);
        struct cp_record *r=&t.f.state.last;
        CHECK(r->command==0x0101 && r->raw_bytes==12 && r->request_pointer==(cp_u64)(unsigned long)body);
        CHECK(r->raw[8]==1 && r->reply_bytes==(t.f.allocations ? 16u : 0u));
        int published=n==7 || (n>=22 && n<=25) || n==37;
        CHECK(r->published==(unsigned)published);
        if (published) {
            CHECK(t.f.state.cec.apply_count==1 && t.f.state.cec.commits==1 && r->control_uncertain==1);
            CHECK(t.f.state.cec.applied_power==1 && t.f.state.cec.desired_power==1);
            CHECK(t.f.state.cec.logical_state==CP_CEC_ON && t.f.state.cec.control.power==(n==37 ? 0u : 1u));
            CHECK(r->reply_owner==CP_OWNER_AP_QUEUE && r->send_rc==0);
            CHECK(r->request_owner==(n==7 ? CP_OWNER_UNCERTAIN : CP_OWNER_FREED));
            CHECK(r->request_free_rc==(n==7 ? -76 : 0) && r->rollback_rc==CP_NOT_CALLED);
            CHECK(t.f.state.owner_bound && t.f.state.request_frees==(n==7 ? 0u : 1u));
            cec_receiver(&t,1);
        } else {
            if (r->rollback_rc==0) before.rollbacks++;
            CHECK(!memcmp(&before,&t.f.state.cec,sizeof(before)));
            CHECK(r->request_owner==CP_OWNER_CALLER && packet(&t.f,body)->alive);
            CHECK(r->request_free_rc==CP_NOT_CALLED && !t.f.enqueued && !t.f.state.owner_bound);
            CHECK(r->reply_owner==(n==6 || (n>=26 && n<=29) || n==36 ? CP_OWNER_UNCERTAIN :
                  t.f.allocations && n!=3 && n!=4 ? CP_OWNER_FREED : CP_OWNER_NONE));
        }
        if (n==0 || n==33) CHECK(r->cec_metadata_rc==-91);
        if (n==3) CHECK(r->allocate_rc==-74);
        if (n==5 || n==6) CHECK(r->send_rc==-75);
        if (n==6) CHECK(r->reply_free_rc==-77 && r->error==-77 && r->reply_pointer);
        if (n>=13 && n<=15) CHECK(r->cec_interrupt_rc==-92 && r->error==-92);
        if (n==22) CHECK(r->cec_interrupt_rc==-96);
        if (n==24) CHECK(r->cec_interrupt_rc==-97);
        if (n==28) CHECK(r->allocate_rc==-94 && r->reply_pointer);
        if (n==20 || n==21 || n==23 || n==25) {
            CHECK(t.f.state.first_failure.error==CP_BUSY && t.f.state.first_failure.request_owner==CP_OWNER_CALLER);
            /* After request free, malloc may reuse its address for the nested packet. */
            CHECK(n==25 || t.f.state.first_failure.request_pointer!=r->request_pointer);
            CHECK(t.f.state.first_failure.raw[8]==0 && r->raw[8]==1);
            CHECK(packet(&t.f,t.f.nested_request)->alive);
        }
        struct cp_record first=t.f.state.first_failure;
        unsigned sends=t.f.sends,releases=t.releases;
        CHECK(cec_send(&t,0,cec_request(&t.f,0,0x81cf614b))==CP_QUARANTINED);
        CHECK(!memcmp(&first,&t.f.state.first_failure,sizeof(first)) && sends==t.f.sends && releases==t.releases);
        CHECK(!t.f.reads && !t.f.writes && !t.f.publishes); done(&t.f);
    }
}
static void *cec_thread(void *c)
{
    struct cec_fixture *t=c;
    return (void *)(unsigned long)cec_send(t,0,cec_request(&t->f,0,0x81cf614b));
}
static void cec_actors_and_mix(void)
{
    struct cec_fixture t; pthread_t thread; void *result;
    cec_init(&t,1);
    CHECK(!cec_send(&t,0,cec_request(&t.f,1,0x81cf614b))); cec_receiver(&t,1);
    CHECK(!pthread_create(&thread,NULL,cec_thread,&t)); CHECK(!pthread_join(thread,&result) && result==NULL);
    cec_receiver(&t,0);
    pid_t pid=fork(); CHECK(pid>=0);
    if (!pid) {
        unsigned value=99;
        _exit(cec_send(&t,0,cec_request(&t.f,1,0x81cf614b))==CP_BAD &&
              cp_cec_get_power(&t.f.state,&value)==CP_BAD && t.f.sends==2 ? 0 : 1);
    }
    int status; CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0);
    CHECK(!t.f.state.quarantined && t.f.state.cec.commits==2); done(&t.f);
    cec_init(&t,0); hdmi_enable(&t.f); audio_enable(&t.f);
    CHECK(!cp_display_bind(&t.f.state,CP_DISPLAY_PROFILE));
    struct cp_mp_state *mp=calloc(1,sizeof(*mp)); CHECK(mp!=NULL);
    CHECK(!cp_mp_create(&t.f.state,mp,MPS_SPARSE_PROFILE,0,&t.transport,&t));
    CHECK(!cp_imaging_bind(&t.f.state,CP_IMAGING_PROFILE));
    cp_u64 generation=t.f.state.instance_generation;
    CHECK(!cp_cec_create(&t.f.state,CP_CEC_PROFILE,0) && t.f.state.instance_generation==generation);
    stage(&t.f,4); control_set(&t.f,CP_HDMI_QID,1,0x81cf614b,0);
    struct da_lease audio=dmm_set(&t.f,0x20,0,0x81cf614b);
    CHECK(!cp_imaging_dispatch(&t.f.state,&t.f.actor,0,CP_IMAGING_QID,CP_IMAGING_SOURCE,
        imaging_request(&t.f,0x402a,1,0xabcdef01),12,&(struct cp_ops){.message_info=cec_info,
        .release=release,.interrupted=context_interrupted},&t));
    struct cp_state before=t.f.state;
    struct cp_mp_state *mp_before=malloc(sizeof(*mp)); CHECK(mp_before!=NULL); *mp_before=*mp;
    unsigned char table[CP_TABLE_BYTES]; memcpy(table,t.f.alias+t.f.offset,sizeof(table));
    t.f.reads=t.f.writes=t.f.publishes=0;
    CHECK(!cec_send(&t,0,cec_request(&t.f,1,0x81cf614b))); cec_receiver(&t,1);
    CHECK(!cec_send(&t,0,cec_request(&t.f,0,0x81cf614b))); cec_receiver(&t,0);
    cec_isolated(&t.f,&before,table); CHECK(!memcmp(mp_before,mp,sizeof(*mp)));
    struct cp_cec_state cec=t.f.state.cec;
    CHECK(dmm_set(&t.f,0x2a,audio.handle,0x8282614b).serial==audio.serial);
    control_set(&t.f,CP_ADF_QID,1,0x81cf614b,0);
    CHECK(!memcmp(&cec,&t.f.state.cec,sizeof(cec)));
    free(mp_before); t.f.state.mp=NULL; free(mp); done(&t.f);
}
static void cec_cases(void)
{
    cec_profiles(); cec_normal(); cec_invalid(); cec_failures(); cec_actors_and_mix();
}
