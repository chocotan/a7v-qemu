/* SPDX-License-Identifier: GPL-2.0-only */
/* Host local-resource tests; no AP producer, reply wait, RTOS event or AF completion evidence. */
static void *area_request(struct fixture *f, cp_u32 cookie)
{
    unsigned char *p=message(f,CP_IMAGING_QID,32,CP_IMAGING_SOURCE);
    p[0]=5; p16(p+2,0x4022); p32(p+4,cookie);
    p16(p+10,320); p16(p+12,240); p16(p+18,1);
    return p;
}
static void area_values(const struct cp_imaging_4022 *p)
{
    CHECK(p->af_area==0 && p->spot_x==320 && p->spot_y==240);
    CHECK(p->focus_area_local_num==0 && p->focus_area_semiwide_num==0 &&
          p->focus_area_semimulti_num==1 && p->focus_area_semiwide_num_ex==0);
    CHECK(p->spot_size==0 && p->tracking_mode==0 && p->horizontal_and_vertical_state==0 &&
          p->registered_state==0 && p->custom_mr_execution_state==0 &&
          p->custom_mr_recall_checkbox_status==0 && p->frame_width==0 && p->frame_height==0);
    CHECK(p->fields_known==CP_IMAGING_4022_FIELDS_KNOWN && p->gate_known==1 &&
          p->clear_state_known==1 && p->change_counter_known==1 && p->gate==0);
    CHECK(!p->route_record_sent && !p->checker_executed && !p->resource_completed && !p->downstream_applied);
}
static void area_initial(const struct cp_state *s)
{
    const struct cp_imaging_4022 *p=&s->imaging.block4022;
    CHECK(p->origin==CP_IMAGING_4022_ORIGIN && p->owner==s &&
          p->resource==(cp_u64)(unsigned long)p && p->generation==s->lease.generation &&
          p->instance_generation==s->instance_generation);
    CHECK(p->initial_writes==20 && p->initial_readbacks==20 && !p->revision &&
          !p->post_handler_event_pending && !p->gate && !p->clear_state && !p->change_counter);
    CHECK(!p->af_area && !p->spot_x && !p->spot_y && !p->focus_area_local_num &&
          !p->focus_area_semiwide_num && !p->focus_area_semimulti_num && !p->focus_area_semiwide_num_ex);
    CHECK(!p->spot_size && !p->tracking_mode && !p->horizontal_and_vertical_state && !p->registered_state &&
          !p->custom_mr_execution_state && !p->custom_mr_recall_checkbox_status && !p->frame_width && !p->frame_height);
    CHECK(p->fields_known==CP_IMAGING_4022_FIELDS_KNOWN && p->gate_known==1 &&
          p->clear_state_known==1 && p->change_counter_known==1);
    CHECK(!p->route_record_sent && !p->checker_executed && !p->resource_completed && !p->downstream_applied);
}
static void area_profiles(void)
{
    struct imaging_fixture t; imaging_init(&t,0);
    static const struct cp_imaging_4022 empty;
    CHECK(!memcmp(&empty,&t.f.state.imaging.block4022,sizeof(empty)));
    CHECK(!cp_imaging_bind(&t.f.state,CP_IMAGING_DISABLED));
    CHECK(!memcmp(&empty,&t.f.state.imaging.block4022,sizeof(empty)));
    void *body=area_request(&t.f,0x8000000cu);
    CHECK(imaging_send(&t,0,body)==CP_BAD && !t.f.state.quarantined && !t.releases && !t.infos);
    CHECK(!memcmp(&empty,&t.f.state.imaging.block4022,sizeof(empty)) && packet(&t.f,body)->alive);
    done(&t.f);
    imaging_init(&t,0); t.f.state.imaging.block4022.gate=1;
    CHECK(cp_imaging_bind(&t.f.state,CP_IMAGING_PROFILE)==CP_BAD && !t.f.state.imaging.enabled);
    done(&t.f);
}
static void area_normal(void)
{
    static const cp_u32 cookies[]={0x8000000cu,0,0xffffffffu,0xaabbccddu};
    static const unsigned char observed[32]={5,0,0x22,0x40,0x0c,0,0,0x80,0,0,0x40,1,0xf0,0,0,0,0,0,1,0};
    struct imaging_fixture t; imaging_init(&t,1);
    struct cp_imaging_4022 *p=&t.f.state.imaging.block4022;
    area_initial(&t.f.state);
    /* Local-only old values: full-width stores must also clear the high bytes. */
    p->af_area=0xaabbcc00u; p->spot_x=0xffff; p->spot_y=0xffff;
    p->focus_area_local_num=p->focus_area_semiwide_num=p->focus_area_semimulti_num=p->focus_area_semiwide_num_ex=0xffff;
    p->spot_size=p->tracking_mode=p->horizontal_and_vertical_state=p->registered_state=0xaabbcc00u;
    p->custom_mr_execution_state=p->custom_mr_recall_checkbox_status=0xaabbcc00u;
    p->frame_width=p->frame_height=0xffff; p->clear_state=0xa5;
    for (unsigned n=0;n<4;n++) {
        unsigned char *body=area_request(&t.f,cookies[n]), raw[32]; memcpy(raw,body,32);
        if (!n) CHECK(!memcmp(raw,observed,32));
        CHECK(!imaging_send(&t,0,body));
        area_values(p);
        CHECK(p->revision==n+1 && p->change_counter==1 && p->clear_state==0 && p->post_handler_event_pending==1);
        CHECK(t.f.state.imaging.accepted==n+1 && t.f.state.imaging.handler_effects==n+1 &&
              t.f.state.imaging.readbacks==2*(n+1) && t.f.state.imaging.dirty_revision==n+1 &&
              t.f.state.imaging.common_dirty==1 && t.f.state.imaging.dirty_pending==1);
        CHECK(t.f.state.last.command==0x4022 && t.f.state.last.raw_bytes==32 &&
              !memcmp(t.f.state.last.raw,raw,32) && t.f.state.last.request_owner==CP_OWNER_FREED &&
              !t.f.state.last.request_free_rc && !t.f.state.last.setter_rc && !t.f.state.last.readback_rc);
        CHECK(t.releases==n+1 && t.f.state.request_frees==n+1 && !t.f.state.last.published &&
              !t.f.state.last.reply_bytes && !t.f.state.last.reply_pointer && t.f.state.last.reply_owner==CP_OWNER_NONE &&
              t.f.state.last.allocate_rc==CP_NOT_CALLED && t.f.state.last.send_rc==CP_NOT_CALLED &&
              t.f.state.last.queue_rc==CP_NOT_CALLED);
    }
    imaging_no_bus_work(&t); done(&t.f);
    imaging_init(&t,1);
    t.transport.read=NULL; t.transport.write=NULL; t.transport.publish=NULL; t.transport.queue=NULL;
    t.transport.allocate=NULL; t.transport.source=NULL; t.transport.send=NULL;
    CHECK(!imaging_send(&t,0,area_request(&t.f,0x8000000cu)));
    CHECK(t.f.state.imaging.block4022.change_counter==1);
    imaging_no_bus_work(&t); done(&t.f);
}
static void area_conditions(void)
{
    for (unsigned n=0;n<8;n++) {
        struct imaging_fixture t; imaging_init(&t,1);
        CHECK(!imaging_send(&t,0,area_request(&t.f,0x8000000cu)));
        struct cp_imaging_4022 *p=&t.f.state.imaging.block4022;
        /* Explicit host-only prestates, not measurements of original Sony objects. */
        p->change_counter=255; p->clear_state=0xa5;
        switch(n) {
        case 0:p->spot_x=0;break; case 1:p->spot_y=0;break;
        case 2:p->af_area=0x12340000u;break; case 3:p->focus_area_semimulti_num=0xffff;break;
        case 4:p->frame_width=0xffff;break; case 5:p->frame_height=0xffff;break;
        case 6:break;
        case 7:p->focus_area_local_num=p->focus_area_semiwide_num=p->focus_area_semiwide_num_ex=0xffff;
            p->spot_size=p->tracking_mode=p->horizontal_and_vertical_state=p->registered_state=0xdeadbeefu;
            p->custom_mr_execution_state=p->custom_mr_recall_checkbox_status=0xdeadbeefu;break;
        }
        CHECK(!imaging_send(&t,0,area_request(&t.f,0xffffffffu)));
        area_values(p);
        CHECK(p->change_counter==(n<4 ? 0u : 255u) && p->clear_state==(n<6 ? 0u : 0xa5u));
        CHECK(p->revision==2 && p->post_handler_event_pending==1 &&
              t.f.state.imaging.accepted==2 && t.f.state.imaging.handler_effects==2 &&
              t.f.state.imaging.readbacks==4 && t.f.state.imaging.dirty_revision==2);
        imaging_no_bus_work(&t); done(&t.f);
    }
}
static void area_rejected(struct imaging_fixture *t,void *body,int size,int sync,const struct cp_actor *a,const struct cp_ops *o)
{
    struct cp_imaging_state before=t->f.state.imaging;
    unsigned char raw[32]; memcpy(raw,body,32);
    CHECK(cp_dispatch(&t->f.state,a,sync,CP_IMAGING_QID,word((unsigned char *)body-12),body,size,o,t)!=0);
    CHECK(t->f.state.quarantined && !memcmp(&before,&t->f.state.imaging,sizeof(before)) && !memcmp(raw,body,32));
    CHECK(t->f.state.last.request_owner==CP_OWNER_CALLER && packet(&t->f,body)->alive);
    CHECK(t->f.state.last.request_free_rc==CP_NOT_CALLED && !t->infos && !t->releases);
    CHECK(!t->f.allocations && !t->f.sends && !t->f.reads && !t->f.writes);
}
static void area_input_invalid(void)
{
    for (int size=-1;size<=64;size++) {
        if (size==32) continue;
        struct imaging_fixture t; imaging_init(&t,1);
        void *body=area_request(&t.f,0x8000000cu);
        area_rejected(&t,body,size,0,&t.f.actor,&t.transport);
        CHECK(t.f.state.last.raw_bytes==(size<=0 ? 0u : size<=40 ? (unsigned)size : 8u));
        done(&t.f);
    }
    for (unsigned at=0;at<32;at++) {
        if (at>=4 && at<8) continue; /* Cookie alone is opaque and accepted above. */
        struct imaging_fixture t; imaging_init(&t,1);
        unsigned char *body=area_request(&t.f,0x8000000cu); body[at]^=1;
        area_rejected(&t,body,32,0,&t.f.actor,&t.transport);
        /* Full-body imaging record no longer depends on the opcode surviving corruption. */
        CHECK(t.f.state.last.raw_bytes==32);
        done(&t.f);
    }
    struct imaging_fixture t; imaging_init(&t,1);
    unsigned char *body=area_request(&t.f,0); p32(body-12,CP_IMAGING_SOURCE+1);
    area_rejected(&t,body,32,0,&t.f.actor,&t.transport); done(&t.f);
    imaging_init(&t,1); body=area_request(&t.f,0);
    memcpy(t.f.state.last.raw,body,32);
    struct cp_imaging_state before=t.f.state.imaging;
    CHECK(cp_dispatch(&t.f.state,&t.f.actor,0,CP_IMAGING_QID,CP_IMAGING_SOURCE,t.f.state.last.raw,32,&t.transport,&t)==CP_BAD);
    CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)) && !t.infos && !t.releases);
    done(&t.f);
    imaging_init(&t,1); before=t.f.state.imaging;
    CHECK(cp_dispatch(&t.f.state,&t.f.actor,0,CP_IMAGING_QID,CP_IMAGING_SOURCE,NULL,32,&t.transport,&t)==CP_BAD);
    CHECK(t.f.state.last.request_owner==CP_OWNER_NONE && !t.infos && !t.releases &&
          !memcmp(&before,&t.f.state.imaging,sizeof(before))); done(&t.f);
}
static void area_state_invalid(void)
{
    for (unsigned n=0;n<76;n++) {
        struct imaging_fixture t; imaging_init(&t,1);
        struct cp_imaging_4022 *p=&t.f.state.imaging.block4022;
        void *body=area_request(&t.f,0x8000000cu);
        const struct cp_actor *a=&t.f.actor; const struct cp_ops *o=&t.transport; int sync=0;
        if (n<15) p->fields_known^=1u<<n;
        else switch(n) {
        case 15:p->fields_known|=0x8000;break;
        case 16:p->owner=NULL;break; case 17:p->generation++;break;
        case 18:p->instance_generation++;break; case 19:p->resource++;break;
        case 20:p->origin++;break; case 21:p->gate_known=0;break; case 22:p->gate_known=2;break;
        case 23:p->gate=1;break; case 24:p->gate=255;break;
        case 25:p->clear_state_known=0;break; case 26:p->clear_state_known=2;break;
        case 27:p->change_counter_known=0;break; case 28:p->change_counter_known=2;break;
        case 29:p->initial_writes=17;break; case 30:p->initial_readbacks=17;break;
        case 31:p->initial_writes=19;break; case 32:p->initial_readbacks=19;break;
        case 33:p->post_handler_event_pending=2;break;
        case 34:p->route_record_sent=1;break; case 35:p->checker_executed=1;break;
        case 36:p->resource_completed=1;break; case 37:p->downstream_applied=1;break;
        case 38:p->revision=(cp_u64)-1;break;
        case 39:t.f.state.imaging.dirty_revision=(cp_u64)-1;break;
        case 40:t.f.state.imaging.accepted=(cp_u64)-1;break;
        case 41:t.f.state.imaging.handler_effects=(cp_u64)-1;break;
        case 42:t.f.state.imaging.readbacks=(cp_u64)-2;break;
        case 43:t.f.state.imaging.readbacks=(cp_u64)-1;break;
        case 44:t.f.state.requests=(cp_u64)-1;break;
        case 45:t.f.state.request_frees=(cp_u64)-1;break;
        case 46:t.f.state.rejected=(cp_u64)-1;break;
        case 47:t.f.state.failures=(cp_u64)-1;break;
        case 48:t.f.state.caller_retained=(cp_u64)-1;break;
        case 49:t.f.state.imaging.common_dirty=2;break;
        case 50:t.f.state.imaging.dirty_pending=2;break;
        case 51:t.f.state.imaging.dirty_pending=1;break;
        case 52:t.f.state.imaging.common_dirty=1;break;
        case 53:t.f.state.imaging.owner=NULL;break;
        case 54:t.f.state.lease.generation++;break;
        case 55:t.f.state.instance_generation++;break;
        case 56:t.f.state.imaging.generation++;break;
        case 57:t.f.state.imaging.instance_generation++;break;
        case 58:t.f.state.phase=CP_UNBOUND;break;
        case 59:sync=1;break;
        case 60:t.f.state.pending=1;break; case 61:t.f.state.quarantined=1;break;
        case 62:t.transport.release=NULL;break; case 63:t.transport.message_info=NULL;break;
        case 64:t.transport.interrupted=NULL;break;
        case 65:o=NULL;break; case 66:a=NULL;break;
        case 67:t.f.actor.is_im=0;break; case 68:t.f.actor.tgid++;break;
        case 69:t.f.actor.leader_cookie=0;break; case 70:t.f.actor.mm_cookie=0;break;
        case 71:t.f.actor.start_time=0;break; case 72:t.f.actor.start_boottime=0;break;
        case 73:t.f.state.lease.generation=0;break;
        case 74:p->generation=0;break; case 75:p->resource=0;break;
        }
        area_rejected(&t,body,32,sync,a,o); done(&t.f);
    }
    for (unsigned n=0;n<6;n++) {
        struct imaging_fixture t; imaging_init(&t,1);
        t.f.state.owner=t.f.actor; t.f.state.owner_bound=1;
        switch(n) {
        case 0:t.f.actor.tgid++;break; case 1:t.f.actor.start_time++;break;
        case 2:t.f.actor.start_boottime++;break; case 3:t.f.actor.self_exec_id++;break;
        case 4:t.f.actor.leader_cookie++;break; case 5:t.f.actor.mm_cookie++;break;
        }
        area_rejected(&t,area_request(&t.f,0),32,0,&t.f.actor,&t.transport); done(&t.f);
    }
}
static void area_failed(struct imaging_fixture *t,void *body,const struct cp_imaging_state *before,unsigned retired,unsigned uncertain)
{
    unsigned char raw[32]; memcpy(raw,body,32);
    struct packet *owned=packet(&t->f,body);
    CHECK(imaging_send(t,0,body)!=0 && t->f.state.quarantined && !t->f.state.pending);
    CHECK(!memcmp(before,&t->f.state.imaging,sizeof(*before)) && t->f.state.last.rollback_rc==0);
    CHECK(t->f.state.last.command==0x4022 && t->f.state.last.raw_bytes==32 && !memcmp(raw,t->f.state.last.raw,32));
    CHECK(t->f.state.last.request_owner==(retired ? CP_OWNER_FREED : uncertain ? CP_OWNER_UNCERTAIN : CP_OWNER_CALLER));
    CHECK(t->releases==(retired || uncertain ? 1u : 0u) && t->f.state.request_frees==retired && owned->alive==!retired);
    CHECK(t->f.state.last.request_free_rc==(retired ? 0 : uncertain ? -76 : CP_NOT_CALLED));
    CHECK(!t->f.state.last.published && !t->f.state.last.reply_pointer && !t->f.state.last.reply_bytes);
    struct cp_record first=t->f.state.first_failure;
    void *retry=area_request(&t->f,0xffffffffu); unsigned releases=t->releases;
    CHECK(imaging_send(t,0,retry)==CP_QUARANTINED && t->releases==releases);
    CHECK(!memcmp(&first,&t->f.state.first_failure,sizeof(first)) && packet(&t->f,retry)->alive);
    imaging_no_bus_work(t);
}
static void area_failures(void)
{
    for (unsigned n=0;n<21;n++) {
        struct imaging_fixture t; imaging_init(&t,1);
        void *body=area_request(&t.f,0x8000000cu);
        struct cp_imaging_state before=t.f.state.imaging;
        if (n<6) {t.metadata_fault=1+(int)(n%3);t.metadata_at=1+n/3;}
        else if (n<10) t.interrupt_at=1+n-6;
        else if (n<18) {t.reenter_at=(n-10)%4==3 ? 99 : 1+(n-10)%4;t.nested_qid=n>=14 ? CP_QID : CP_IMAGING_QID;}
        else if (n==18) t.f.fail_request_free=1;
        else {t.corrupt_at=n==19 ? 1 : 3;t.corrupt_field=0;}
        area_failed(&t,body,&before,n==9 || n==13 || n==17,n==18);
        if (n>=10 && n<18) {
            CHECK(t.f.state.first_failure.error==CP_BUSY &&
                  t.f.state.first_failure.request_pointer==(cp_u64)(unsigned long)t.f.nested_request &&
                  packet(&t.f,t.f.nested_request)->alive);
        }
        done(&t.f);
    }
    /* Every original body byte is immutable, including opaque cookies and reserved +9. */
    for (unsigned stage=1;stage<=3;stage++) for (unsigned at=0;at<32;at++) {
        struct imaging_fixture t; imaging_init(&t,1); void *body=area_request(&t.f,0x8000000cu);
        struct cp_imaging_state before=t.f.state.imaging;
        t.mutate_body=body;t.mutate_byte=at;t.mutate_at=stage;
        area_failed(&t,body,&before,0,0);done(&t.f);
    }
}
struct area_fault_fixture {
    struct imaging_fixture t;
    unsigned state_at, state_byte;
};
static int area_fault_interrupt(void *c)
{
    struct area_fault_fixture *a=c;
    int rc=imaging_interrupt(c);
    if (a->t.interrupts==a->state_at)
        ((volatile unsigned char *)&a->t.f.state.imaging.block4022)[a->state_byte]^=1;
    return rc;
}
static void area_state_faults(void)
{
    /* Includes identities, known flags, all 20 volatile values, counters, flags and padding. */
    for (unsigned stage=1;stage<=4;stage++) for (unsigned at=0;at<sizeof(struct cp_imaging_4022);at++) {
        struct area_fault_fixture a; memset(&a,0,sizeof(a)); imaging_init(&a.t,1);
        a.t.transport.interrupted=area_fault_interrupt;a.state_at=stage;a.state_byte=at;
        struct cp_imaging_state before=a.t.f.state.imaging;
        void *body=area_request(&a.t.f,0x8000000cu);
        area_failed(&a.t,body,&before,stage==4,0);done(&a.t.f);
    }
}
static void *area_thread(void *c)
{
    struct imaging_fixture *t=c;
    return (void *)(unsigned long)imaging_send(t,0,area_request(&t->f,0x8000000cu));
}
static void area_actors(void)
{
    struct imaging_fixture t; imaging_init(&t,1);
    pthread_t thread; void *result;
    CHECK(!pthread_create(&thread,NULL,area_thread,&t));
    CHECK(!pthread_join(thread,&result) && result==NULL && t.f.state.owner_bound && t.releases==1);
    pid_t pid=fork(); CHECK(pid>=0);
    if (!pid) {
        void *body=area_request(&t.f,0x8000000cu);
        _exit(imaging_send(&t,0,body)==CP_BAD && t.releases==1 && packet(&t.f,body)->alive ? 0 : 1);
    }
    int status; CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0);
    CHECK(!t.f.state.quarantined && t.releases==1);imaging_no_bus_work(&t);done(&t.f);
}
static void area_mixed(void)
{
    static const unsigned commands[]={0x40b8,0x402a,0x40af,0x401c,0x404e,0x4043,0x409c,0x4070,0x4028};
    struct release_fixture *t=release_init(1,1);
    for (unsigned n=0;n<9;n++) {
        unsigned command=commands[n];
        unsigned bytes=command==0x401c ? 24 : command==0x4028 ? 32 :
            command==0x404e || command==0x4043 || command==0x409c ? 8 : 12;
        unsigned char *body=message(&t->f,CP_IMAGING_QID,bytes,CP_IMAGING_SOURCE);
        body[0]=5;p16(body+2,command);
        if (command==0x402a || command==0x40af) body[8]=1;
        CHECK(!tracking_call(t,body));
        area_initial(&t->f.state);
    }
    CHECK(t->f.state.imaging.accepted==9 && t->f.state.imaging.handler_effects==9 &&
          t->f.state.imaging.readbacks==18 && t->f.state.imaging.dirty_revision==7);
    struct cp_state *before=malloc(sizeof(*before));CHECK(before);*before=t->f.state;
    struct cp_mp_state *mp_before=malloc(sizeof(*mp_before));CHECK(mp_before);*mp_before=*t->mp;
    unsigned char *table=malloc(CP_TABLE_BYTES);CHECK(table);memcpy(table,t->f.alias+t->f.offset,CP_TABLE_BYTES);
    unsigned reads=t->f.reads;
    CHECK(!tracking_call(t,area_request(&t->f,0x8000000cu)));
    const struct cp_imaging_4022 *p=&t->f.state.imaging.block4022;area_values(p);
    CHECK(p->revision==1 && p->change_counter==1 && p->clear_state==0 && p->post_handler_event_pending==1);
    CHECK(t->f.state.imaging.accepted==10 && t->f.state.imaging.handler_effects==10 &&
          t->f.state.imaging.readbacks==20 && t->f.state.imaging.dirty_revision==8);
    CHECK(t->f.frees==10 && t->f.state.request_frees==before->request_frees+1 &&
          t->f.state.last.request_owner==CP_OWNER_FREED && t->f.state.last.raw_bytes==32);
    CHECK(!t->f.allocations && !t->f.sends && !t->f.writes && !t->f.queue_checks && t->f.reads==reads &&
          !t->f.state.last.published && t->f.state.last.allocate_rc==CP_NOT_CALLED &&
          t->f.state.last.send_rc==CP_NOT_CALLED && !t->f.state.last.reply_pointer);
    /* Replace only the deliberately changed resource and shared transaction diagnostics. */
    before->imaging.block4022=t->f.state.imaging.block4022;
    before->imaging.dirty_revision++;before->imaging.accepted++;before->imaging.handler_effects++;before->imaging.readbacks+=2;
    CHECK(!memcmp(&before->imaging,&t->f.state.imaging,sizeof(before->imaging)));
    CHECK(!memcmp(&before->hdmi,&t->f.state.hdmi,sizeof(before->hdmi)) &&
          !memcmp(&before->audio,&t->f.state.audio,sizeof(before->audio)) &&
          !memcmp(&before->cec,&t->f.state.cec,sizeof(before->cec)) &&
          !memcmp(&before->release,&t->f.state.release,sizeof(before->release)) &&
          !memcmp(&before->selector,&t->f.state.selector,sizeof(before->selector)) &&
          !memcmp(&before->lease,&t->f.state.lease,sizeof(before->lease)) && t->f.state.phase==CP_ENABLED);
    CHECK(!memcmp(mp_before,t->mp,sizeof(*mp_before)) && !memcmp(table,t->f.alias+t->f.offset,CP_TABLE_BYTES));
    free(table);free(mp_before);free(before);release_done(t);
}
static void *select_request(struct fixture *f, cp_u32 cookie, unsigned value, unsigned extra)
{
    unsigned char *p=message(f,CP_IMAGING_QID,12,CP_IMAGING_SOURCE);
    p[0]=5; p16(p+2,0x4023); p32(p+4,cookie); p[8]=(unsigned char)value; p[10]=(unsigned char)extra;
    return p;
}
static void select_4023(void)
{
    struct imaging_fixture t; imaging_init(&t,1);
    struct cp_imaging_4022 *p=&t.f.state.imaging.block4022;
    CHECK(p->initial_writes==20 && p->initial_readbacks==20 && p->state_804_known==1 && p->value_89c_known==1);
    CHECK(!p->state_804 && !p->value_89c && !p->revision && !p->change_counter);
    /* Same value: C false, counter untouched, but both stores and the event still happen. */
    CHECK(!imaging_send(&t,0,select_request(&t.f,0x8000000du,0,0x37)));
    CHECK(!p->state_804 && p->value_89c==0x37 && p->revision==1 && !p->change_counter && !p->clear_state);
    /* 0 -> 1 is a real toggle: clear P+2fa byte and bump the counter. */
    CHECK(!imaging_send(&t,0,select_request(&t.f,0x8000000du,1,0x37)));
    CHECK(p->state_804==1 && p->change_counter==1 && !p->clear_state && p->revision==2);
    /* 1 -> 0 toggles back. */
    CHECK(!imaging_send(&t,0,select_request(&t.f,0x8000000du,0,0)));
    CHECK(!p->state_804 && p->change_counter==2 && !p->clear_state && p->revision==3);
    /* 0 -> 2 changes the value but is not a 0/1 toggle: counter stays. */
    CHECK(!imaging_send(&t,0,select_request(&t.f,0x8000000du,2,0)));
    CHECK(p->state_804==2 && p->change_counter==2 && p->revision==4);
    /* Equal value with a manually raised clear byte is preserved (C false). */
    p->clear_state=1;
    CHECK(!imaging_send(&t,0,select_request(&t.f,0x8000000du,2,0)));
    CHECK(p->clear_state==1 && p->change_counter==2 && p->revision==5);
    /* The local G byte stays pinned unknown->0; a nonzero value is refused, never guessed. */
    p->gate=1;
    {
        struct cp_imaging_4022 before=*p;
        void *body=select_request(&t.f,0x8000000du,2,0);
        CHECK(imaging_send(&t,0,body)==CP_BAD && packet(&t.f,body)->alive);
        CHECK(!memcmp(&before,p,sizeof(before)));
        done(&t.f);
        return;
    }
    /* The whole 0..255 u8 range is an unconditional store in the original handler. */
    CHECK(!imaging_send(&t,0,select_request(&t.f,0x8000000du,0xff,0xff)));
    CHECK(p->state_804==0xff && p->value_89c==0xff && p->change_counter==2 && p->revision==7);
    done(&t.f);
    for (unsigned n=0;n<4;n++) {
        struct imaging_fixture r; imaging_init(&r,1);
        struct cp_imaging_4022 before=r.f.state.imaging.block4022;
        void *body=select_request(&r.f,0x8000000du,3,0);
        switch (n) {
        case 0: p16((unsigned char *)body-8,8); break;
        case 1: p16((unsigned char *)body-8,16); break;
        case 2: p32((unsigned char *)body-12,CP_IMAGING_SOURCE+1); break;
        default: ((unsigned char *)body)[1]=1; break;
        }
        CHECK(imaging_send(&r,0,body)==CP_BAD && packet(&r.f,body)->alive);
        CHECK(!memcmp(&before,&r.f.state.imaging.block4022,sizeof(before)));
        CHECK(r.f.state.quarantined && r.f.state.last.request_free_rc==CP_NOT_CALLED);
        done(&r.f);
    }
}
static void af_area_4022_cases(void)
{
    unsigned before=checks;
    area_profiles();area_normal();area_conditions();area_input_invalid();area_state_invalid();
    area_failures();area_state_faults();area_actors();area_mixed();select_4023();
    printf("CP_IMAGING_4022_HOST_PASS {\"checks\":%u,\"actual_fields\":15,\"initial_writes\":20,\"initial_readbacks\":20,\"mixed_accepted\":10,\"mixed_dirty_revision\":8,\"ap_wait_reply_verified\":false,\"rtos_event_executed\":false,\"fc\":false,\"lcd\":false}\n",checks-before);
}
