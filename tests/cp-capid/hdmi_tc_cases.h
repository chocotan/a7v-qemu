/* SPDX-License-Identifier: GPL-2.0-only */
/* Included after hdmi_cases.h; retain its premium/ADF fixtures unchanged. */
static void *tc_request(struct fixture *f,cp_u32 value,cp_u32 src)
{
    unsigned char *p=control_request(f,CP_HDMI_QID,value,src,0);
    p16(p+2,0x0109); return p;
}
static void tc_receiver(struct fixture *f,cp_u32 src)
{
    static const unsigned char expected[12]={0x00,0x25,0x09,0x81,0x0c,0,1,0,0,0,0,0};
    void *p=f->enqueued; struct packet *m=packet(f,p);
    CHECK(m->qid==src && word((unsigned char *)p-12)==CP_HDMI_QID && m->queued && m->bytes==12);
    CHECK(f->state.last.published && f->state.last.reply_owner==CP_OWNER_AP_QUEUE);
    CHECK(!memcmp(p,expected,sizeof(expected)));
    unsigned frees=f->frees,receiver_frees=f->receiver_frees;
    m->queued=0; f->enqueued=NULL; CHECK(!release(f,src,p)); f->receiver_frees++;
    CHECK(f->frees==frees+1 && f->receiver_frees==receiver_frees+1);
}
static void tc_set(struct fixture *f,cp_u32 value,cp_u32 src)
{
    struct cp_hdmi_values before,after;
    CHECK(!cp_hdmi_readback(&f->state,&before));
    void *p=tc_request(f,value,src);
    CHECK(!dispatch(f,0,CP_HDMI_QID,p));
    CHECK(f->state.last.command==0x0109 && !f->state.last.setter_rc && !f->state.last.readback_rc);
    CHECK(f->state.last.request_owner==CP_OWNER_FREED && !f->state.last.request_free_rc);
    CHECK(!memcmp(&before,&f->state.last.control_before,sizeof(before)));
    CHECK(!cp_hdmi_readback(&f->state,&after) && after.tc_known==1 && after.tc_output==value);
    CHECK(!memcmp(&after,&f->state.last.control_after,sizeof(after)));
    before.tc_output=value; before.tc_known=1;
    CHECK(!memcmp(&before,&after,sizeof(after)));
    tc_receiver(f,src);
}
static void hdmi_tc_normal(void)
{
    struct fixture f; init(&f); hdmi_enable(&f);
    struct cp_hdmi_values v; CHECK(!cp_hdmi_readback(&f.state,&v) && !v.tc_known);
    CHECK(!f.state.hdmi.parameter.tc_known && !f.state.hdmi.tc_output_writes && !f.state.hdmi.tc_output_readbacks);
    f.state.hdmi.parameter.tc_output=0xa5c37ef0u;
    CHECK(!cp_hdmi_readback(&f.state,&v) && !v.tc_known && v.tc_output==0xa5c37ef0u);
    CHECK(cp_hdmi_set_tc_output(&f.state,2)==CP_BAD && cp_hdmi_set_tc_output(&f.state,0x100)==CP_BAD);
    CHECK(!f.state.hdmi.parameter.tc_known && f.state.hdmi.parameter.tc_output==0xa5c37ef0u && !f.state.hdmi.tc_output_writes);
    unsigned char table[CP_TABLE_BYTES]; memcpy(table,f.alias+f.offset,sizeof(table));
    struct cp_state before=f.state;
    unsigned char *p=tc_request(&f,0,0x81cf614b);
    static const unsigned char request_bytes[12]={0x00,0x25,0x09,0x01,0x0c,0,1,0,0,0,0,0};
    CHECK(!memcmp(p,request_bytes,sizeof(request_bytes))); CHECK(!release(&f,CP_HDMI_QID,p));
    tc_set(&f,0,0x81cf614b); tc_set(&f,1,0x81cf6000); tc_set(&f,0,0x81cf6fff); tc_set(&f,0,0x81cf614b);
    CHECK(f.state.hdmi.tc_output_writes==4 && f.state.hdmi.tc_output_readbacks==4);
    CHECK(f.state.hdmi.commits==4 && f.state.request_frees==4 && f.receiver_frees==4);
    CHECK(f.allocations==4 && f.sends==4 && f.queue_checks==8 && !f.reads && !f.writes && !f.publishes);
    CHECK(!memcmp(table,f.alias+f.offset,sizeof(table)) && !memcmp(&before.lease,&f.state.lease,sizeof(before.lease)));
    CHECK(!memcmp(&before.audio,&f.state.audio,sizeof(before.audio)) && before.mp==f.state.mp);
    CHECK(!memcmp(&before.imaging,&f.state.imaging,sizeof(before.imaging)) && !memcmp(&before.cec,&f.state.cec,sizeof(before.cec)));
    CHECK(!memcmp(&before.hdmi.routes,&f.state.hdmi.routes,sizeof(before.hdmi.routes)));
    CHECK(!memcmp(&before.hdmi.manager,&f.state.hdmi.manager,sizeof(before.hdmi.manager)));
    CHECK(!memcmp(&before.hdmi.shared,&f.state.hdmi.shared,sizeof(before.hdmi.shared)));
    CHECK(!memcmp(&before.hdmi.wrapper,&f.state.hdmi.wrapper,sizeof(before.hdmi.wrapper)));
    CHECK(!memcmp(&before.hdmi.parameter.id,&f.state.hdmi.parameter.id,sizeof(before.hdmi.parameter.id)));
    CHECK(!f.state.hdmi.premium_writes && !f.state.hdmi.premium_readbacks && !f.state.hdmi.format_writes && !f.state.hdmi.format_readbacks);
    control_set(&f,CP_HDMI_QID,2,0x81cf614b,0); control_set(&f,CP_ADF_QID,1,0x81cf614b,0);
    tc_set(&f,1,0x81cf614b);
    CHECK(f.state.hdmi.parameter.premium_selector==2 && f.state.hdmi.shared.raw_premium==2 && f.state.hdmi.adf.format==1);
    stage(&f,4); CHECK(f.state.phase==CP_ENABLED && !cp_hdmi_readback(&f.state,&v) && v.tc_known==1 && v.tc_output==1);
    CHECK(f.state.hdmi.tc_output_writes==5 && f.state.hdmi.tc_output_readbacks==5); done(&f);
    init(&f); CHECK(!cp_hdmi_create(&f.state,CP_CAPID_ONLY)); p=tc_request(&f,0,0x81cf614b);
    CHECK(dispatch(&f,0,CP_HDMI_QID,p)==CP_BAD && !f.state.quarantined && !f.state.owner_bound);
    CHECK(!f.state.hdmi.parameter.tc_known && !f.allocations && packet(&f,p)->alive); done(&f);
}
static void hdmi_tc_bindings(void)
{
    for (unsigned n=0;n<32;n++) {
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
        case 5:m->created=0;break;
        case 6:m->bound=0;break;
        case 7:m->current_state.state=CP_CONNECTOR_CONNECTED;break;
        case 8:m->parameter.tc_known=2;break;
        case 9:m->parameter.tc_known=1;m->parameter.tc_output=0x100;break;
        case 10:m->enabled=0;break;
        }
        struct cp_hdmi_values v;
        CHECK(cp_hdmi_readback(&f.state,&v)==CP_BAD && cp_hdmi_set_tc_output(&f.state,0)==CP_BAD);
        void *p=tc_request(&f,0,0x81cf614b);
        CHECK(dispatch(&f,0,CP_HDMI_QID,p)==CP_BAD && packet(&f,p)->alive && !f.enqueued);
        CHECK(!m->tc_output_writes && !m->tc_output_readbacks && !f.allocations && !f.state.owner_bound); done(&f);
    }
    struct fixture f; init(&f); hdmi_enable(&f);
    struct cp_state copied=f.state; struct cp_hdmi_values v;
    CHECK(cp_hdmi_readback(&copied,&v)==CP_BAD && cp_hdmi_set_tc_output(&copied,0)==CP_BAD);
    CHECK(!copied.hdmi.tc_output_writes && !f.state.hdmi.parameter.tc_known);
    struct cp_hdmi_parameter parameter=f.state.hdmi.parameter;
    f.state.hdmi.wrapper.parameter=&parameter;
    CHECK(cp_hdmi_set_tc_output(&f.state,0)==CP_BAD && !parameter.tc_known && !f.state.hdmi.tc_output_writes); done(&f);
}
static void hdmi_tc_routes(void)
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
        CHECK(cp_hdmi_set_tc_output(&f.state,0)==CP_BAD);
        void *p=tc_request(&f,0,0x81cf614b);
        CHECK(dispatch(&f,0,CP_HDMI_QID,p)==CP_BAD && !f.enqueued && packet(&f,p)->alive);
        CHECK(!f.state.hdmi.parameter.tc_known && !f.allocations && !f.state.hdmi.tc_output_writes); done(&f);
    }
}
static void hdmi_tc_invalid(void)
{
    for (unsigned n=0;n<23;n++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        unsigned char *p=tc_request(&f,0,0x81cf614b); int sync=0; cp_u32 qid=CP_HDMI_QID;
        switch(n) {
        case 0:p16(p,0x2501);break; case 1:p16(p,0x2004);break;
        case 2:p16(p+2,0x0209);break; case 3:p16(p+2,0x8109);break; case 4:p16(p+2,0xdddd);break;
        case 5:p16(p+4,16);break; case 6:p16(p+6,0);break; case 7:p16(p+6,2);break;
        case 8:p32(p+8,2);break; case 9:p32(p+8,0x100);break;
        case 10:p32(p+8,0x10000);break; case 11:p32(p+8,0x1000000);break; case 12:p32(p+8,0xffffffffu);break;
        case 13:p32(p-12,0x81cf5fff);break; case 14:p32(p-12,0x81cf7000);break; case 15:p32(p-12,0x80306abc);break;
        case 16:p32(p-8,11);break; case 17:p32(p-8,13);break; case 18:sync=1;break;
        case 19:f.actor.is_im=0;break; case 20:stage(&f,1);f.actor.self_exec_id++;break;
        case 21:qid=CP_HDMI_QID+1;break; case 22:qid=CP_ADF_QID;break;
        }
        unsigned allocations=f.allocations;
        unsigned char before[12]; memcpy(before,p,sizeof(before));
        CHECK(dispatch(&f,sync,qid,p)==CP_BAD && !f.enqueued && packet(&f,p)->alive);
        CHECK(!memcmp(p,before,sizeof(before)) && !f.state.hdmi.parameter.tc_known && f.allocations==allocations);
        CHECK(!f.state.hdmi.tc_output_writes && !f.state.hdmi.tc_output_readbacks && !f.state.hdmi.commits);
        CHECK(f.state.quarantined==(n!=21)); done(&f);
    }
}
static int tc_corrupt_queue(void *context,cp_u32 qid,struct cp_queue *out)
{
    struct fixture *f=context; int rc=queue(context,qid,out);
    if (f->queue_checks==2) {
        if (f->corrupt_control==3) f->state.hdmi.parameter.tc_output^=1;
        if (f->corrupt_control==4) f->state.hdmi.parameter.tc_known=0;
    }
    return rc;
}
static void hdmi_tc_failures(void)
{
    for (unsigned known=0;known<2;known++) for (unsigned n=0;n<13;n++) {
        struct fixture f; init(&f); hdmi_enable(&f);
        cp_u32 raw=known ? 1u : 0xa5c37ef0u;
        f.state.hdmi.parameter.tc_output=raw; f.state.hdmi.parameter.tc_known=known;
        CHECK(!cp_hdmi_set_premium(&f.state,2) && !cp_hdmi_set_format(&f.state,1));
        void *p=tc_request(&f,0,0x81cf614b);
        struct cp_ops tc_ops=ops;
        switch(n) {
        case 0:f.fail_allocate=1;break; case 1:f.null_allocate=1;break;
        /* async registration is tolerated on the AP-facing queue; broadcast/sync still collide. */
        case 2:f.bad_queue=1;f.bad_queue_field=1;break;
        case 3:f.bad_queue=2;f.bad_queue_field=2;break;
        case 4:f.fail_send=1;break; case 5:f.fail_send=1;f.fail_reply_free=1;break;
        case 6:f.fail_request_free=1;break; case 7:f.reenter=1;break;
        case 8:f.reenter_before=1;break; case 9:f.corrupt_control=1;break;
        case 10:f.corrupt_control=2;break;
        case 11:f.corrupt_control=3;tc_ops.queue=tc_corrupt_queue;break;
        case 12:f.corrupt_control=4;tc_ops.queue=tc_corrupt_queue;break;
        }
        CHECK(cp_dispatch(&f.state,&f.actor,0,CP_HDMI_QID,0x81cf614b,p,12,&tc_ops,&f)!=0);
        CHECK(f.state.quarantined && !f.state.pending && f.state.last.control_before.tc_output==raw && f.state.last.control_before.tc_known==known);
        CHECK(f.state.last.control_after.tc_output==0 && f.state.last.control_after.tc_known==1);
        CHECK(f.state.hdmi.tc_output_writes==1 && f.state.hdmi.tc_output_readbacks==1);
        if (n==6 || n==7) {
            CHECK(f.state.last.published && f.state.hdmi.commits==1 && !f.state.hdmi.rollbacks);
            CHECK(f.state.last.rollback_rc==CP_NOT_CALLED && f.state.hdmi.parameter.tc_known==1 && !f.state.hdmi.parameter.tc_output);
            if (n==6) CHECK(packet(&f,p)->alive && f.state.last.request_owner==CP_OWNER_PROVIDER && f.state.last.request_free_rc==-76);
            else CHECK(f.state.last.request_owner==CP_OWNER_FREED && f.state.request_frees==1);
            tc_receiver(&f,0x81cf614b); CHECK(f.receiver_frees==1);
        } else {
            CHECK(!f.state.last.published && !f.enqueued && packet(&f,p)->alive);
            CHECK(f.state.last.request_owner==CP_OWNER_CALLER && !f.state.hdmi.commits && !f.state.request_frees);
            if (n==10) CHECK(f.state.last.control_uncertain && f.state.last.rollback_rc==CP_BAD && !f.state.hdmi.rollbacks);
            else {
                struct cp_hdmi_values v; CHECK(!cp_hdmi_readback(&f.state,&v) && v.tc_output==raw && v.tc_known==known);
                CHECK(f.state.hdmi.rollbacks==1 && !f.state.last.rollback_rc && !f.state.last.control_uncertain);
            }
            if (n==5) CHECK(f.state.last.reply_owner==CP_OWNER_PROVIDER && f.state.last.reply_free_rc==-77);
            if (n==8) CHECK(f.state.first_failure.request_pointer==(cp_u64)(unsigned long)f.nested_request);
        }
        CHECK(f.state.hdmi.shared.raw_premium==2 && f.state.hdmi.parameter.premium_selector==2 && f.state.hdmi.adf.format==1);
        CHECK(f.state.hdmi.premium_writes==1 && f.state.hdmi.premium_readbacks==1 && f.state.hdmi.format_writes==1 && f.state.hdmi.format_readbacks==1);
        CHECK(f.state.phase==CP_BOUND && !f.state.lease_published && !f.publishes && !f.reads && !f.writes);
        struct cp_record first=f.state.first_failure;
        void *again=tc_request(&f,1,0x81cf6012);
        CHECK(dispatch(&f,0,CP_HDMI_QID,again)==CP_QUARANTINED && packet(&f,again)->alive);
        CHECK(!memcmp(&first,&f.state.first_failure,sizeof(first))); done(&f);
    }
    for (unsigned endpoint=0;endpoint<2;endpoint++) {
        struct fixture f; init(&f); hdmi_enable(&f); tc_set(&f,1,0x81cf614b);
        control_set(&f,CP_HDMI_QID,2,0x81cf614b,0); control_set(&f,CP_ADF_QID,1,0x81cf614b,0);
        f.fail_send=1; cp_u32 qid=endpoint ? CP_ADF_QID : CP_HDMI_QID;
        void *p=control_request(&f,qid,0,0x81cf614b,0);
        CHECK(dispatch(&f,0,qid,p)==-75 && packet(&f,p)->alive && !f.enqueued);
        struct cp_hdmi_values v; CHECK(!cp_hdmi_readback(&f.state,&v) && v.tc_known==1 && v.tc_output==1 && v.raw==2 && v.selector==2 && v.format==1);
        CHECK(f.state.hdmi.tc_output_writes==1 && f.state.hdmi.tc_output_readbacks==1 && f.state.hdmi.rollbacks==1); done(&f);
    }
}
static void hdmi_tc_cases(void)
{
    hdmi_tc_normal(); hdmi_tc_bindings(); hdmi_tc_routes(); hdmi_tc_invalid(); hdmi_tc_failures();
}
