/* SPDX-License-Identifier: GPL-2.0-only */
/* Included by the existing owned-transport fixture; no duplicate delivery adapter. */
static void p16(void *p,unsigned v) { unsigned short n=(unsigned short)v; memcpy(p,&n,2); }
static void *control_request(struct fixture *f,cp_u32 qid,cp_u32 value,cp_u32 src,cp_u32 reserved)
{
    unsigned bytes=qid==CP_ADF_QID ? 36 : 12;
    unsigned char *p=message(f,qid,bytes,src),*inner=p;
    if (qid==CP_ADF_QID) {
        p32(p,src); p32(p+4,0xa0a0a0a0u); p16(p+8,1); p16(p+10,36);
        p32(p+12,24); p32(p+16,36); p32(p+20,reserved); inner=p+24;
    }
    p16(inner,qid==CP_ADF_QID ? 0x2004 : 0x2500);
    p16(inner+2,qid==CP_ADF_QID ? 0x0304 : 0x0102); p16(inner+4,12); p16(inner+6,1);
    p32(inner+8,value); return p;
}
static void control_receiver(struct fixture *f,cp_u32 qid,cp_u32 src)
{
    unsigned char expected[36]={0},*inner=expected;
    void *p=f->enqueued; struct packet *m=packet(f,p);
    CHECK(m->qid==src && word((unsigned char *)p-12)==qid && m->queued);
    CHECK(f->state.last.published && f->state.last.reply_owner==CP_OWNER_AP_QUEUE);
    CHECK(m->bytes==(qid==CP_ADF_QID ? 36u : 12u));
    if (qid==CP_ADF_QID) {
        p32(expected+4,0xa0a0a0a0u); p16(expected+8,1); p16(expected+10,36);
        p32(expected+12,24); p32(expected+16,36); inner+=24;
    }
    p16(inner,qid==CP_ADF_QID ? 0x2004 : 0x2500);
    p16(inner+2,qid==CP_ADF_QID ? 0x8304 : 0x8102); p16(inner+4,12); p16(inner+6,1);
    CHECK(!memcmp(p,expected,m->bytes));
    m->queued=0; f->enqueued=NULL; CHECK(!release(f,src,p)); f->receiver_frees++;
}
static void hdmi_enable(struct fixture *f)
{
    struct cp_hdmi_values v;
    CHECK(!cp_hdmi_create(&f->state,CP_HDMI_PROFILE));
    CHECK(f->state.hdmi.created==7 && f->state.hdmi.bound==4 && f->state.instance_generation==1);
    CHECK(!cp_hdmi_readback(&f->state,&v) && !v.raw && !v.selector && !v.format && !v.active);
    CHECK(f->state.hdmi.manager.id.owner==&f->state && f->state.hdmi.manager.current_state==&f->state.hdmi.current_state);
    CHECK(f->state.hdmi.routes.source==CP_ROUTES_EXPLICIT_EMPTY_EXTERNAL_V1);
    CHECK(cp_hdmi_create(&f->state,CP_CAPID_ONLY)==CP_BAD); /* Reconfiguration cannot replace live objects. */
}
static void control_set(struct fixture *f,cp_u32 qid,cp_u32 value,cp_u32 src,cp_u32 reserved)
{
    void *p=control_request(f,qid,value,src,reserved);
    CHECK(!dispatch(f,0,qid,p));
    CHECK(f->state.last.setter_rc==0 && f->state.last.readback_rc==0);
    CHECK(f->state.last.request_owner==CP_OWNER_FREED && f->state.last.request_free_rc==0);
    control_receiver(f,qid,src);
}
static void hdmi_normal(void)
{
    struct fixture f; init(&f); hdmi_enable(&f);
    unsigned reads=f.reads,writes=f.writes;
    control_set(&f,CP_HDMI_QID,2,0x81cf6000,0);
    CHECK(f.state.hdmi.shared.raw_premium==2 && f.state.hdmi.parameter.premium_selector==2);
    CHECK(f.state.hdmi.premium_writes==1 && f.state.hdmi.premium_readbacks==1);
    control_set(&f,CP_HDMI_QID,2,0x81cf6fff,0);
    CHECK(f.state.hdmi.premium_writes==2);
    control_set(&f,CP_ADF_QID,1,0x81cf6123,0xdeadbeef);
    CHECK(f.state.hdmi.adf.format==1);
    control_set(&f,CP_ADF_QID,0,0x81cf6147,0x7f);
    control_set(&f,CP_ADF_QID,0,0x81cf6011,0);
    CHECK(f.state.hdmi.format_writes==3 && f.state.hdmi.format_readbacks==3);
    CHECK(f.state.phase==CP_BOUND && !f.state.lease_published && !f.publishes);
    CHECK(f.reads==reads && f.writes==writes && f.state.hdmi.commits==5);
    CHECK(f.state.hdmi.routes.mask==0 && f.state.hdmi.routes.notifications==0);
    stage(&f,4); CHECK(f.state.phase==CP_ENABLED && f.state.hdmi.shared.raw_premium==2);
    CHECK(f.receiver_frees==9 && f.state.request_frees==9); done(&f);
    init(&f); hdmi_enable(&f); stage(&f,4);
    control_set(&f,CP_ADF_QID,1,0x81cf60ab,0x12345678);
    control_set(&f,CP_HDMI_QID,1,0x81cf60bc,0);
    control_set(&f,CP_HDMI_QID,0,0x81cf60bd,0);
    /* Further 2500 commands are kept in an explicit local store; original per-command
     * semantics are unverified and only the wire shape is validated. */
    {
        void *p=control_request(&f,CP_HDMI_QID,0,0x81cf614b,0);
        cp_u32 got=0;
        p16((unsigned char *)p+2,0x0127); p32((unsigned char *)p+8,0x802a0116u);
        CHECK(!dispatch(&f,0,CP_HDMI_QID,p));
        CHECK(f.state.last.setter_rc==0 && f.state.last.readback_rc==0 &&
              f.state.last.request_owner==CP_OWNER_FREED);
        CHECK(!cp_hdmi_get_generic(&f.state,0x0127,&got) && got==0x802a0116u);
        CHECK(f.state.hdmi.generic_count==1 && f.state.hdmi.generic_writes==1);
    }
    CHECK(f.state.phase==CP_ENABLED && !f.state.hdmi.shared.raw_premium && !f.state.hdmi.parameter.premium_selector);
    CHECK(f.state.hdmi.adf.format==1); done(&f);
    init(&f); CHECK(!cp_hdmi_create(&f.state,CP_CAPID_ONLY));
    void *p=control_request(&f,CP_HDMI_QID,1,0x81cf6147,0);
    CHECK(dispatch(&f,0,CP_HDMI_QID,p)==CP_BAD && !f.state.quarantined && !f.state.owner_bound);
    CHECK(f.state.first_outside.qid==CP_HDMI_QID && !f.state.instance_generation); stage(&f,4); done(&f);
}
static void hdmi_bindings(void)
{
    for (unsigned n=0;n<7*3+7;n++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        struct cp_hdmi_model *m=&f.state.hdmi;
        struct cp_object *objects[]={&m->manager.id,&m->current_state.id,&m->shared.id,&m->wrapper.id,
                                    &m->parameter.id,&m->adf.id,&m->routes.id};
        if (n<21) {
            struct cp_object *o=objects[n/3];
            if (n%3==0) o->owner=NULL;
            else if (n%3==1) o->generation++;
            else o->bytes--;
        } else switch(n-21) {
        case 0:m->manager.current_state=(void *)1;break;
        case 1:m->manager.shared=(void *)1;break;
        case 2:m->shared.wrapper=(void *)1;break;
        case 3:m->wrapper.parameter=(void *)1;break;
        case 4:f.state.instance_generation++;break;
        case 5:m->created=1;break;
        case 6:m->current_state.state=CP_CONNECTOR_UNKNOWN;break;
        }
        struct cp_hdmi_values v; CHECK(cp_hdmi_readback(&f.state,&v)==CP_BAD);
        void *p=control_request(&f,CP_HDMI_QID,2,0x81cf6147,0);
        CHECK(dispatch(&f,0,CP_HDMI_QID,p)==CP_BAD && packet(&f,p)->alive && !f.enqueued);
        CHECK(!m->premium_writes && !f.allocations && !f.state.owner_bound); done(&f);
    }
    struct fixture f; init(&f); hdmi_enable(&f);
    CHECK(!cp_hdmi_set_premium(&f.state,255));
    struct cp_hdmi_values v; CHECK(!cp_hdmi_readback(&f.state,&v) && v.raw==255 && v.selector==0);
    done(&f);
}
static void hdmi_routes(void)
{
    for (unsigned n=0;n<13;n++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        struct cp_route_inventory *r=&f.state.hdmi.routes;
        switch(n) {
        case 0:r->known=0;break; case 1:r->source=CP_ROUTES_UNKNOWN;break;
        case 2:r->connector=CP_CONNECTOR_UNKNOWN;break; case 3:r->connector=CP_CONNECTOR_CONNECTED;break;
        case 4:r->count=1;break; case 5:r->capacity=1;break; case 6:r->entries=(void *)1;break;
        case 7:r->guard244=1;break; case 8:r->guard246=1;break; case 9:r->mask=8;break;
        case 10:r->notifications=1;break; case 11:r->aggregate=1;break; case 12:r->cached[1]=1;break;
        }
        void *p=control_request(&f,CP_ADF_QID,1,0x81cf6147,0);
        CHECK(dispatch(&f,0,CP_ADF_QID,p)==CP_BAD && !f.state.hdmi.adf.format && !f.enqueued);
        CHECK(packet(&f,p)->alive && !f.allocations && !f.state.hdmi.format_writes); done(&f);
    }
}
static void hdmi_invalid(void)
{
    for (unsigned n=0;n<27;n++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        cp_u32 qid=n<10 ? CP_HDMI_QID : CP_ADF_QID;
        unsigned char *p=control_request(&f,qid,1,0x81cf6147,0),*inner=p+(qid==CP_ADF_QID ? 24 : 0);
        int synchronous=0;
        switch(n) {
        case 0:p32(inner+8,3);break; case 1:p32(inner+8,0x101);break;
        case 2:p16(inner,0x2501);break; case 3:p16(inner+2,0x1020);break;
        case 4:p16(inner+4,16);break; case 5:p16(inner+6,2);break;
        case 6:p32(p-12,0x81cf5fff);break; case 7:p32(p-12,0x81cf7000);break;
        case 8:synchronous=1;break; case 9:p32(p-8,11);break;
        case 10:p32(p,0x81cf6148);break; case 11:p32(p+4,0xa0a0a001);break;
        case 12:p16(p+8,2);break; case 13:p16(p+10,40);break;
        case 14:p32(p+12,25);break; case 15:p32(p+16,35);break;
        /* Unknown ADF tags are echoed, not refused; the inner length is still enforced. */
        case 16:p16(inner+4,24);break; case 17:p16(inner+4,10);break;
        case 18:p16(inner+4,8);break; case 19:p16(inner+6,0);break;
        case 20:p32(inner+8,2);break; case 21:p32(inner+8,0x100);break;
        case 22:p32(p-8,35);break; case 23:p32(p-8,37);break;
        case 24:f.actor.is_im=0;break;
        case 25:stage(&f,1); f.actor.self_exec_id++;break;
        case 26:qid=0x9062ffff;break;
        }
        unsigned char before[36]; unsigned bytes=packet(&f,p)->bytes; memcpy(before,p,bytes);
        CHECK(dispatch(&f,synchronous,qid,p)==CP_BAD && !f.enqueued && packet(&f,p)->alive);
        CHECK(!memcmp(p,before,bytes) && !f.state.hdmi.commits && !f.state.hdmi.premium_writes && !f.state.hdmi.format_writes);
        CHECK(f.state.quarantined==(n!=26)); done(&f);
    }
}
static void hdmi_async_queue_ok(void)
{
    /* v66 evidence: the AP-facing queue reports one registered async callback while no message
     * is waiting. That is the normal receive binding, so the reply must still be delivered. */
    for (unsigned at=1;at<=2;at++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        void *p=control_request(&f,CP_HDMI_QID,1,0x81cf6147,0);
        f.bad_queue=(int)at; f.bad_queue_field=0;
        CHECK(!dispatch(&f,0,CP_HDMI_QID,p));
        /* last.queue is the final pre-send stat; the injected async callback is visible when it
         * was applied to that call, and never counts as a waiting message. */
        CHECK(f.state.last.published && !f.state.last.queue.queued && !f.state.last.queue.broadcast &&
              f.state.last.queue.async_callbacks==(at==2 ? 1u : 0u));
        control_receiver(&f,CP_HDMI_QID,0x81cf6147);
        CHECK(f.state.hdmi.commits==1 && !f.state.hdmi.rollbacks);
        done(&f);
    }
}
static void hdmi_failures(void)
{
    for (unsigned endpoint=0;endpoint<2;endpoint++) for (unsigned n=0;n<11;n++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        cp_u32 qid=endpoint ? CP_ADF_QID : CP_HDMI_QID;
        void *p=control_request(&f,qid,1,0x81cf6147,0);
        switch(n) {
        case 0:f.fail_allocate=1;break; case 1:f.null_allocate=1;break;
        /* async callback registration is the normal receive binding; broadcast/sync still collide. */
        case 2:f.bad_queue=1;f.bad_queue_field=1;break;
        case 3:f.bad_queue=2;f.bad_queue_field=2;break;
        case 4:f.fail_send=1;break; case 5:f.fail_send=1;f.fail_reply_free=1;break;
        case 6:f.fail_request_free=1;break; case 7:f.reenter=1;break;
        case 8:f.reenter_before=1;break; case 9:f.corrupt_control=1;break;
        case 10:f.corrupt_control=2;break;
        }
        CHECK(dispatch(&f,0,qid,p)!=0 && f.state.quarantined && !f.state.pending);
        if (n==6 || n==7) {
            CHECK(f.state.last.published && f.state.hdmi.commits==1 && !f.state.hdmi.rollbacks);
            CHECK(f.state.last.rollback_rc==CP_NOT_CALLED);
            CHECK(endpoint ? f.state.hdmi.adf.format==1 : f.state.hdmi.shared.raw_premium==1);
            if (n==6) CHECK(packet(&f,p)->alive && f.state.last.request_owner==CP_OWNER_PROVIDER);
            else CHECK(f.state.last.request_owner==CP_OWNER_FREED);
            control_receiver(&f,qid,0x81cf6147);
        } else {
            CHECK(!f.state.last.published && !f.enqueued && packet(&f,p)->alive);
            CHECK(f.state.last.request_owner==CP_OWNER_CALLER && !f.state.hdmi.commits);
            if (n==10) CHECK(f.state.last.control_uncertain && f.state.last.rollback_rc==CP_BAD);
            else CHECK(!f.state.hdmi.shared.raw_premium && !f.state.hdmi.parameter.premium_selector &&
                       !f.state.hdmi.adf.format && f.state.hdmi.rollbacks==1 && f.state.last.rollback_rc==0);
            if (n==5) CHECK(f.state.last.reply_owner==CP_OWNER_PROVIDER && f.state.last.reply_free_rc==-77);
            if (n==8) CHECK(f.state.first_failure.request_pointer==(cp_u64)(unsigned long)f.nested_request);
        }
        CHECK(f.state.phase==CP_BOUND && !f.state.lease_published && !f.publishes);
        struct cp_record first=f.state.first_failure;
        void *again=control_request(&f,qid,0,0x81cf6012,0);
        CHECK(dispatch(&f,0,qid,again)==CP_QUARANTINED && packet(&f,again)->alive);
        CHECK(!memcmp(&first,&f.state.first_failure,sizeof(first))); done(&f);
    }
}
static void hdmi_nonzero_rollback(void)
{
    for (unsigned endpoint=0;endpoint<2;endpoint++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        control_set(&f,CP_HDMI_QID,2,0x81cf6147,0);
        control_set(&f,CP_ADF_QID,1,0x81cf6147,0);
        f.fail_send=1;
        cp_u32 qid=endpoint ? CP_ADF_QID : CP_HDMI_QID;
        void *p=control_request(&f,qid,0,0x81cf6147,0);
        CHECK(dispatch(&f,0,qid,p)==-75 && !f.enqueued && packet(&f,p)->alive);
        struct cp_hdmi_values after;
        CHECK(!cp_hdmi_readback(&f.state,&after) && after.raw==2 && after.selector==2 && after.format==1);
        CHECK(f.state.last.rollback_rc==0 && f.state.hdmi.commits==2 && f.state.hdmi.rollbacks==1);
        done(&f);
    }
}
/* ADF is one frame family: 24 byte header, inner block length size-24. Only the 0x0304 format
 * write is modelled; the other observed shapes are echoed back with the response bit. */
static void adf_frame(unsigned char *p,unsigned size,cp_u32 src,unsigned command,unsigned payload)
{
    p32(p,src); p32(p+4,0xa0a0a0a0u); p16(p+8,1); p16(p+10,size);
    p32(p+12,24); p32(p+16,size);
    p16(p+24,0x2004); p16(p+26,command); p16(p+28,size-24); p16(p+30,1);
    if (size > 32) memset(p+32,0xa5,size-32);
    (void)payload;
}
static void oneway_control_cases(void)
{
    for (unsigned fault=0;fault<3;fault++) {
        struct fixture f;init(&f);hdmi_enable(&f);
        unsigned char *p=message(&f,CP_ONEWAY_QID,4,0xa5a5a5a5);
        p32(p,fault==1?0:0x58064);
        if (fault==2) f.fail_request_free=1;
        int rc=dispatch(&f,0,CP_ONEWAY_QID,p);
        cp_u32 got=0;
        CHECK(!f.enqueued && !f.allocations && !f.sends && !f.state.replies);
        if (!fault) {
            CHECK(!rc && !cp_hdmi_get_generic(&f.state,CP_ONEWAY_QID,&got) && got==0x58064);
            CHECK(f.state.last.request_owner==CP_OWNER_FREED && f.state.request_frees==1);
        } else {
            CHECK(rc && cp_hdmi_get_generic(&f.state,CP_ONEWAY_QID,&got)==CP_BAD);
            CHECK(!f.state.hdmi.generic_count && !f.state.hdmi.generic_writes);
        }
        done(&f);
    }
}

static void digital_level_cases(void)
{
    for (unsigned fault=0;fault<5;fault++) {
        struct fixture f;init(&f);hdmi_enable(&f);
        cp_u32 src=0x81cf614c,got=9;
        CHECK(!cp_hdmi_set_generic(&f.state,CP_LEVEL_KEY,0));
        struct cp_hdmi_model before=f.state.hdmi;
        unsigned char *p=message(&f,CP_LEVEL_QID,48,src);
        memset(p,0,48);p32(p,3);
        if (fault==1) f.fail_allocate=1;
        if (fault==2) f.fail_send=1;
        if (fault==3) p32(p,2);
        if (fault==4) p[47]=1;
        int rc=dispatch(&f,0,CP_LEVEL_QID,p);
        if (fault) {
            CHECK(rc && !f.enqueued);
            CHECK(!memcmp(before.generic,f.state.hdmi.generic,sizeof before.generic));
            CHECK(before.generic_writes==f.state.hdmi.generic_writes);
        } else {
            CHECK(!rc && !cp_hdmi_get_generic(&f.state,CP_LEVEL_KEY,&got) && got==1);
            struct packet *m=packet(&f,f.enqueued);
            CHECK(m->bytes==48 && word(m->body)==3 && word((unsigned char *)m->body+40)==0);
            m->queued=0;f.enqueued=NULL;CHECK(!release(&f,src,m->body));f.receiver_frees++;
            p=message(&f,CP_LEVEL_QID,48,src);memset(p,0,48);p32(p,4);
            CHECK(!dispatch(&f,0,CP_LEVEL_QID,p));
            CHECK(!cp_hdmi_get_generic(&f.state,CP_LEVEL_KEY,&got) && got==0);
            m=packet(&f,f.enqueued);m->queued=0;f.enqueued=NULL;
            CHECK(!release(&f,src,m->body));f.receiver_frees++;
        }
        done(&f);
    }
    {
        struct fixture f;init(&f);hdmi_enable(&f);
        unsigned char *p=message(&f,CP_ADF_QID,36,0x81cf614c);
        adf_frame(p,36,0x81cf614c,0x0211,0);p32(p+32,0x10100);
        CHECK(!dispatch(&f,0,CP_ADF_QID,p));
        cp_u32 got=0;CHECK(!cp_hdmi_get_generic(&f.state,0x20040211,&got) && got==0x10100);
        struct packet *m=packet(&f,f.enqueued);CHECK(word((unsigned char *)m->body+32)==0);
        m->queued=0;f.enqueued=NULL;CHECK(!release(&f,0x81cf614c,m->body));f.receiver_frees++;
        done(&f);
    }
}

static void adf_path_cases(void)
{
    for (unsigned fault=0;fault<5;fault++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        cp_u32 src=0x81cf614c,got=0;
        CHECK(!cp_hdmi_set_generic(&f.state,CP_ADF_PATH_KEY,4));
        CHECK(!cp_hdmi_set_generic(&f.state,0x0127,0x1234));
        struct cp_hdmi_model before=f.state.hdmi;
        unsigned char *p=message(&f,CP_ADF_QID,36,src);
        adf_frame(p,36,src,0x0202,0); p32(p+32,7);
        if (fault==1) f.fail_allocate=1;
        if (fault==2) f.fail_send=1;
        if (fault==3) p[33]=3;
        if (fault==4) p[35]=1;
        int rc=dispatch(&f,0,CP_ADF_QID,p);
        if (fault) {
            CHECK(rc && !f.enqueued);
            CHECK(!memcmp(before.generic,f.state.hdmi.generic,sizeof before.generic));
            CHECK(before.generic_count==f.state.hdmi.generic_count && before.generic_writes==f.state.hdmi.generic_writes);
        } else {
            CHECK(!rc && !cp_hdmi_get_generic(&f.state,CP_ADF_PATH_KEY,&got) && got==7);
            CHECK(!cp_hdmi_get_generic(&f.state,0x0127,&got) && got==0x1234);
            struct packet *m=packet(&f,f.enqueued);
            CHECK(m->bytes==36 && m->qid==src);
            CHECK((((unsigned char *)m->body)[26]|((unsigned)((unsigned char *)m->body)[27]<<8))==0x8202 &&
                  word((unsigned char *)m->body+32)==0);
            CHECK(f.state.last.setter_rc==0 && f.state.last.readback_rc==0);
            m->queued=0;f.enqueued=NULL;CHECK(!release(&f,src,m->body));f.receiver_frees++;
        }
        done(&f);
    }
}

static void adf_echo_cases(void)
{
    /* Real shapes from ap-batch-v79-20261109-150643/152409; unmodelled commands must be
     * accepted and echoed so one unknown record no longer quarantines the whole CP state. */
    static const unsigned shapes[] = {8u, 14u, 336u, 312u};
    static const cp_u32 commands[] = {0x020au, 0x0311u, 0x0207u, 0x0208u};
    for (unsigned n = 0; n < 4; ++n) {
        struct fixture f; init(&f); hdmi_enable(&f);
        unsigned size = 24 + shapes[n], src = 0x81cf614d;
        unsigned char expect[400];
        unsigned char *p = message(&f, CP_ADF_QID, size, src);
        adf_frame(p, size, src, commands[n], 0xa5a5a5a5u);
        if (n == 1) { p16(p+32, 0xfcae); p16(p+34, 0xfcae); }
        memcpy(expect, p, size); p16(expect+26, commands[n] | 0x8000u);
        CHECK(!dispatch(&f, 0, CP_ADF_QID, p));
        CHECK(f.state.last.published && f.state.last.reply_owner == CP_OWNER_AP_QUEUE);
        CHECK(f.state.last.setter_rc == 0);
        struct packet *m = packet(&f, f.enqueued);
        CHECK(m->qid == src && m->queued && m->bytes == size);
        CHECK(!memcmp(m->body, expect, size));
        CHECK(!f.state.hdmi.adf.format && f.state.hdmi.format_writes == 0);
        m->queued = 0; f.enqueued = NULL; CHECK(!release(&f, src, m->body)); f.receiver_frees++;
        done(&f);
    }
    /* A 48 byte tag 0x1000 frame on the ADF endpoint is echoed, not refused (run 154645). */
    {
        struct fixture f; init(&f); hdmi_enable(&f);
        unsigned size = 48, src = 0x81cf614f;
        unsigned char expect[48];
        unsigned char *p = message(&f, CP_ADF_QID, size, src);
        p32(p, src); p32(p+4, 0xa0a0a0a0u); p16(p+8, 1); p16(p+10, size);
        p32(p+12, 24); p32(p+16, size);
        p16(p+24, 0x1000); p16(p+26, 0x0205u); p16(p+28, size-24); p16(p+30, 2);
        memset(p+32, 0x11, size-32);
        memcpy(expect, p, size); p16(expect+26, 0x8205u);
        CHECK(!dispatch(&f, 0, CP_ADF_QID, p));
        struct packet *m = packet(&f, f.enqueued);
        CHECK(m->qid == src && m->bytes == size && !memcmp(m->body, expect, size));
        CHECK(!f.state.hdmi.adf.format);
        m->queued = 0; f.enqueued = NULL; CHECK(!release(&f, src, m->body)); f.receiver_frees++;
        done(&f);
    }
    /* The 36 byte 0x0304 reply is unchanged, and the frame shape is still enforced. */
    for (unsigned n = 0; n < 4; ++n) {
        struct fixture f; init(&f); hdmi_enable(&f);
        unsigned size = 24 + (n == 0 ? 6u : n == 1 ? 400u : 8u);
        unsigned char *p = message(&f, CP_ADF_QID, size, 0x81cf6147);
        adf_frame(p, size, 0x81cf6147, 0x0311u, 0);
        if (n == 2) p16(p + 10, size + 1);
        if (n == 3) p16(p + 28, 9);
        CHECK(dispatch(&f, 0, CP_ADF_QID, p) == CP_BAD && !f.enqueued && !f.allocations);
        done(&f);
    }
}
/* HDMI parameters are 12 byte inner frames; a larger admitted frame carries no model and is
 * echoed with the response bit (run 154304: sync 0x0101, 16 bytes, aborted the AP). */
static void hdmi_echo_cases(void)
{
    static const unsigned sizes[] = {16u, 20u};
    static const cp_u32 commands[] = {0x0101u, 0x0103u};
    for (unsigned n = 0; n < 2; ++n) {
        struct fixture f; init(&f); hdmi_enable(&f);
        unsigned size = sizes[n], src = 0x81cf614f;
        unsigned char expect[32];
        unsigned char *p = message(&f, CP_HDMI_QID, size, src);
        p16(p, 0x2500); p16(p+2, commands[n]); p16(p+4, size); p16(p+6, 1);
        memset(p+8, 0, size-8);
        memcpy(expect, p, size); p16(expect+2, commands[n] | 0x8000u);
        CHECK(!dispatch(&f, 0, CP_HDMI_QID, p));
        CHECK(f.state.last.published && f.state.last.setter_rc == 0);
        struct packet *m = packet(&f, f.enqueued);
        CHECK(m->qid == src && m->queued && m->bytes == size && !memcmp(m->body, expect, size));
        CHECK(!f.state.hdmi.generic_count && !f.state.hdmi.adf.format);
        m->queued = 0; f.enqueued = NULL; CHECK(!release(&f, src, m->body)); f.receiver_frees++;
        done(&f);
    }
    /* The proven 12 byte family still rejects a size that disagrees with its own length. */
    for (unsigned n = 0; n < 2; ++n) {
        struct fixture f; init(&f); hdmi_enable(&f);
        unsigned char *p = message(&f, CP_HDMI_QID, 12, 0x81cf6147);
        p16(p, 0x2500); p16(p+2, 0x0102u); p16(p+4, 12); p16(p+6, 1);
        if (n == 0) p16(p+4, 16); else p16(p+6, 2);
        CHECK(dispatch(&f, 0, CP_HDMI_QID, p) == CP_BAD && !f.enqueued && !f.allocations);
        done(&f);
    }
}
/* The 24 byte CP application header reaches several endpoints; tag 0x2001 is only proven for
 * 0x9059000e, the rest carry tag 0x1000 frames (runs 154645/155004). All are answered by the
 * same protocol acknowledgement, never by rendered content. */
static void app_channel_cases(void)
{
    static const cp_u32 qids[] = {0x9059000eu, 0x905a0048u, 0x90590818u};
    static const unsigned tags[] = {0x2001u, 0x1000u, 0x1000u};
    static const unsigned sizes[] = {36u, 48u, 48u};
    for (unsigned n = 0; n < 3; ++n) {
        struct fixture f; init(&f); hdmi_enable(&f);
        unsigned size = sizes[n], src = 0x81cf614f;
        unsigned char expect[48];
        unsigned char *p = message(&f, qids[n], size, src);
        p32(p, src); p32(p+4, 0xa0a0a0a0u); p16(p+8, 1); p16(p+10, size);
        p32(p+12, 24); p32(p+16, size);
        p16(p+24, tags[n]); p16(p+26, 0x0205u); p16(p+28, size-24); p16(p+30, n ? 2 : 1);
        memcpy(expect, p, size); p16(expect+26, 0x0205u | 0x8000u);
        CHECK(!dispatch(&f, 0, qids[n], p));
        struct packet *m = packet(&f, f.enqueued);
        CHECK(m->qid == src && m->bytes == size && !memcmp(m->body, expect, size));
        CHECK(f.state.last.published && f.state.last.command == 0x0205u);
        m->queued = 0; f.enqueued = NULL; CHECK(!release(&f, src, m->body)); f.receiver_frees++;
        done(&f);
    }
    /* A frame whose inner length disagrees with its own size is still refused. */
    {
        struct fixture f; init(&f); hdmi_enable(&f);
        unsigned size = 48, src = 0x81cf614f;
        unsigned char *p = message(&f, 0x905a0048u, size, src);
        p32(p, src); p32(p+4, 0xa0a0a0a0u); p16(p+8, 1); p16(p+10, size);
        p32(p+12, 24); p32(p+16, size);
        p16(p+24, 0x1000); p16(p+26, 0x0205u); p16(p+28, 0x20); p16(p+30, 2);
        CHECK(dispatch(&f, 0, 0x905a0048u, p) == CP_BAD && !f.enqueued);
        done(&f);
    }
}
static void app_get_pin_cases(void)
{
    /* get_infra_pin: 24B inner request, 32B inner reply with the destination pin id appended. */
    struct fixture f; init(&f); hdmi_enable(&f);
    cp_u32 qid = 0x905a0048u, src = 0x81cf614e;
    unsigned char expect[56];
    unsigned char *p = message(&f, qid, 48, src);
    p32(p, src); p32(p+4, 0xa0a0a0a0u); p16(p+8, 1); p16(p+10, 48);
    p32(p+12, 24); p32(p+16, 48);
    p16(p+24, 0x1000); p16(p+26, 0); p16(p+28, 24); p16(p+30, 2);
    p32(p+32, 0); p32(p+36, 2); p32(p+40, 3); p32(p+44, 0);
    memcpy(expect, p, 48); p16(expect+26, 0x8000u);
    p16(expect+10, 56); p32(expect+16, 56); p16(expect+28, 32);
    p32(expect+48, qid); p32(expect+52, 0);
    CHECK(!dispatch(&f, 0, qid, p));
    struct packet *m = packet(&f, f.enqueued);
    CHECK(m->qid == src && m->bytes == 56 && !memcmp(m->body, expect, 56));
    CHECK(f.state.last.published && f.state.last.command == 0);
    m->queued = 0; f.enqueued = NULL; CHECK(!release(&f, src, m->body)); f.receiver_frees++;
    done(&f);
    /* The same frame on the HDMI pin endpoint must keep the HDMI readback intact. */
    init(&f); hdmi_enable(&f);
    qid = 0x909a015au;
    p = message(&f, qid, 48, src);
    p32(p, src); p32(p+4, 0xa0a0a0a0u); p16(p+8, 1); p16(p+10, 48);
    p32(p+12, 24); p32(p+16, 48);
    p16(p+24, 0x1000); p16(p+26, 0); p16(p+28, 24); p16(p+30, 2);
    p32(p+36, 1); p32(p+40, 1);
    memset(expect, 0, 56); memcpy(expect, p, 48); p16(expect+26, 0x8000u);
    p16(expect+10, 56); p32(expect+16, 56); p16(expect+28, 32);
    p32(expect+48, qid);
    CHECK(!dispatch(&f, 0, qid, p));
    m = packet(&f, f.enqueued);
    CHECK(m->qid == src && m->bytes == 56 && !memcmp(m->body, expect, 56));
    CHECK(!f.state.hdmi.adf.format && !f.state.hdmi.shared.raw_premium);
    m->queued = 0; f.enqueued = NULL; CHECK(!release(&f, src, m->body)); f.receiver_frees++;
    done(&f);
    /* A nonzero status field is not a proven get-pin request. */
    init(&f); hdmi_enable(&f);
    p = message(&f, qid, 48, src);
    p32(p, src); p32(p+4, 0xa0a0a0a0u); p16(p+8, 1); p16(p+10, 48);
    p32(p+12, 24); p32(p+16, 48);
    p16(p+24, 0x1000); p16(p+26, 0); p16(p+28, 24); p16(p+30, 2);
    p32(p+44, 1);
    CHECK(dispatch(&f, 0, qid, p) == CP_BAD && !f.enqueued);
    done(&f);
}
static void hdmi_cases(void)
{
    CHECK(cp_hdmi_profile_valid(CP_CAPID_ONLY) && cp_hdmi_profile_valid(CP_HDMI_PROFILE));
    CHECK(!cp_hdmi_profile_valid(NULL) && !cp_hdmi_profile_valid("ready"));
    hdmi_normal(); hdmi_async_queue_ok(); hdmi_bindings(); hdmi_routes(); hdmi_invalid(); hdmi_failures(); hdmi_nonzero_rollback();
    oneway_control_cases(); digital_level_cases(); adf_path_cases(); adf_echo_cases(); hdmi_echo_cases(); app_channel_cases(); app_get_pin_cases();
}
