/* SPDX-License-Identifier: GPL-2.0-only */
/* Included after release_cases.h: its fixture binds the real CAP and no-frame source. */
static void *tracking_request(struct release_fixture *t, cp_u32 cookie)
{
    unsigned char *p=message(&t->f,CP_IMAGING_QID,8,CP_IMAGING_SOURCE);
    p[0]=5; p16(p+2,0x404e); p32(p+4,cookie); return p;
}
static int tracking_call(struct release_fixture *t,void *p)
{
    t->input=p;
    return cp_dispatch(&t->f.state,&t->f.actor,0,CP_IMAGING_QID,
        word((unsigned char *)p-12),p,(int)word((unsigned char *)p-8),&t->transport,t);
}
static void tracking_normal(void)
{
    static const unsigned char work[12]={1,9,0,0,0,0,0,0,1,0,0,0};
    static const cp_u32 cookies[]={0x80000004u,0,0xffffffffu,0x12345678u};
    for (unsigned n=0;n<4;n++) {
        struct release_fixture *t=release_init(1,1);
        struct cp_imaging_tracking *q=&t->f.state.imaging.tracking;
        CHECK(q->owner==&t->f.state && q->mode_known==1 && q->mode==0 &&
              q->origin==CP_IMAGING_TRACKING_ORIGIN && q->resource==(cp_u64)(unsigned long)q);
        CHECK(q->initial_writes==1 && q->initial_readbacks==1 && !q->queued && !q->submitted);
        if (n&1) {
            unsigned char *p=message(&t->f,CP_IMAGING_QID,12,CP_IMAGING_SOURCE);
            p[0]=5; p16(p+2,0x40b8); t->input=p;
            CHECK(!cp_dispatch(&t->f.state,&t->f.actor,0,CP_IMAGING_QID,CP_IMAGING_SOURCE,p,12,&t->transport,t));
        }
        struct cp_state *before=malloc(sizeof(*before)); CHECK(before); *before=t->f.state;
        struct cp_mp_state *mp_before=malloc(sizeof(*mp_before)); CHECK(mp_before); *mp_before=*t->mp;
        unsigned char *table=malloc(CP_TABLE_BYTES); CHECK(table); memcpy(table,t->f.alias+t->f.offset,CP_TABLE_BYTES);
        void *p=tracking_request(t,cookies[n]); unsigned char input[8]; memcpy(input,p,8);
        unsigned frees=t->f.frees,reads=t->f.reads;
        CHECK(!tracking_call(t,p));
        CHECK(q->queued==1 && q->work_bytes==12 && q->submitted==1 && !memcmp(q->work,work,12));
        CHECK(!q->dequeued && !q->processed && !q->completed && q->mode_known==1 && q->mode==0 &&
              q->post_handler_event_pending==1);
        CHECK(t->f.state.imaging.common_dirty==before->imaging.common_dirty &&
              t->f.state.imaging.dirty_revision==before->imaging.dirty_revision &&
              t->f.state.imaging.dirty_pending==before->imaging.dirty_pending);
        CHECK(!memcmp(&t->f.state.imaging.block401c,&before->imaging.block401c,sizeof(before->imaging.block401c)));
        CHECK(t->f.state.imaging.accepted==before->imaging.accepted+1 &&
              t->f.state.imaging.handler_effects==before->imaging.handler_effects+1 &&
              t->f.state.imaging.readbacks==before->imaging.readbacks+2);
        CHECK(t->f.state.last.command==0x404e && t->f.state.last.raw_bytes==8 && !memcmp(t->f.state.last.raw,input,8));
        CHECK(t->f.state.last.request_owner==CP_OWNER_FREED && t->f.state.last.request_free_rc==0);
        CHECK(t->f.frees==frees+1 && t->f.reads==reads+260 && !t->f.writes && !t->f.allocations && !t->f.sends);
        CHECK(!t->f.enqueued && t->f.state.last.allocate_rc==CP_NOT_CALLED &&
              t->f.state.last.send_rc==CP_NOT_CALLED && !t->f.state.last.published && !t->f.state.last.reply_pointer);
        CHECK(!memcmp(&before->hdmi,&t->f.state.hdmi,sizeof(before->hdmi)) &&
              !memcmp(&before->audio,&t->f.state.audio,sizeof(before->audio)) &&
              !memcmp(&before->cec,&t->f.state.cec,sizeof(before->cec)) &&
              !memcmp(&before->release,&t->f.state.release,sizeof(before->release)));
        mp_before->model_work=t->mp->model_work;
        CHECK(!memcmp(mp_before,t->mp,sizeof(*mp_before)) && !memcmp(table,t->f.alias+t->f.offset,CP_TABLE_BYTES));
        struct cp_imaging_state pending=t->f.state.imaging;
        void *second=tracking_request(t,0x80000005u);
        CHECK(tracking_call(t,second)==CP_BUSY && !memcmp(&pending,&t->f.state.imaging,sizeof(pending)));
        CHECK(t->f.state.last.request_owner==CP_OWNER_CALLER && packet(&t->f,second)->alive);
        CHECK(t->f.frees==frees+1 && !memcmp(q->work,work,12));
        free(table); free(mp_before); free(before); release_done(t);
    }
}
static void tracking_invalid(void)
{
    for (unsigned n=0;n<50;n++) {
        struct release_fixture *t=release_init(1,1);
        unsigned char *p=tracking_request(t,0x80000004u);
        struct cp_imaging_tracking *q=&t->f.state.imaging.tracking;
        switch(n) {
        case 0:p[0]=1;break; case 1:p[1]=1;break; case 2:p16(p+2,0x404f);break;
        case 3:p32(p-8,7);break; case 4:p32(p-8,9);break;
        case 5:p32(p-12,CP_IMAGING_SOURCE+1);break;
        case 6:q->owner=NULL;break; case 7:q->generation++;break;
        case 8:q->instance_generation++;break; case 9:q->resource++;break;
        case 10:q->origin++;break; case 11:q->mode_known=0;break;
        case 12:q->mode=1;break; case 13:q->mode=255;break;
        case 14:q->initial_writes=0;break; case 15:q->initial_readbacks=0;break;
        case 16:q->queued=1;break; case 17:q->work_bytes=1;break;
        case 18:q->submitted=1;break; case 19:q->dequeued=1;break;
        case 20:q->processed=1;break; case 21:q->completed=1;break;
        case 22:q->work[11]=1;break;
        case 23:t->f.state.producers=1;break; case 24:t->f.state.borrowers=1;break;
        case 25:t->mp->no_frame.available_frames=1;break; case 26:t->mp->no_frame.held_buffers=1;break;
        case 27:t->mp->registry.slots[8].presence=MPS_SLOT_PRESENT;break;
        case 28:t->mp->registry.slots[0].presence=MPS_SLOT_UNKNOWN;break;
        case 29:t->mp->no_frame.resource++;break; case 30:t->mp->identity.actor++;break;
        case 31:t->mp->control.pending_actions=1;break; case 32:t->mp->pending=1;break;
        case 33:t->mp->quarantined=1;break; case 34:t->mp->parent=NULL;break;
        case 35:t->mp->registry.profile=MPS_SOURCE_INVENTORY;break;
        case 36:t->f.alias[t->f.offset]^=1;break;
        case 37:t->f.alias[t->f.offset+CP_TABLE_BYTES-1]=1;break;
        case 38:t->transport.read=NULL;break; case 39:t->transport.dmm_identity=NULL;break;
        case 40:t->f.actor.self_exec_id++;break; case 41:t->f.state.lease.generation++;break;
        case 42:t->f.state.lease_published=0;break; case 43:t->f.state.phase=CP_HEADER_SYNCED;break;
        case 44:t->f.fail_read=1;break; case 45:t->f.corrupt_read=130;break;
        case 46:t->f.audio_identity_fault=11;break;
        case 47:q->post_handler_event_pending=2;break;
        case 48:p32(p-8,12);break; case 49:p32(p-8,24);break;
        }
        struct cp_imaging_state before=t->f.state.imaging;
        CHECK(tracking_call(t,p)!=0 && t->f.state.quarantined && !t->f.state.pending);
        CHECK(!memcmp(&before,&t->f.state.imaging,sizeof(before)) && packet(&t->f,p)->alive);
        CHECK(t->f.state.last.raw_bytes==imaging_raw_expect(p));
        CHECK(t->f.state.last.request_owner==CP_OWNER_CALLER && !t->f.frees && !t->f.sends && !t->f.allocations);
        release_done(t);
    }
}
static void tracking_failures(void)
{
    for (unsigned n=0;n<14;n++) {
        struct release_fixture *t=release_init(1,1); void *p=tracking_request(t,0x80000004u);
        struct cp_imaging_state before=t->f.state.imaging;
        switch(n) {
        case 0:t->info_at=1;t->info_fault=1;break;
        case 1:t->info_at=2;t->info_fault=2;break;
        case 2:t->interrupt_at=1;break; case 3:t->interrupt_at=2;break; case 4:t->interrupt_at=3;break;
        case 5:t->reenter_at=2;break;
        case 6:t->f.fail_request_free=1;break;
        case 7:t->read_at=130;t->read_action=1;break;
        case 8:t->read_at=260;t->read_action=2;break;
        case 9:t->read_at=260;t->read_action=3;break;
        case 10:t->info_at=1;t->info_fault=5;break;
        case 11:t->info_at=2;t->info_fault=3;break;
        case 12:t->f.fail_read=260;break;
        case 13:t->interrupt_at=4;break;
        }
        CHECK(tracking_call(t,p)!=0 && t->f.state.quarantined && !t->f.state.pending);
        CHECK(!memcmp(&before,&t->f.state.imaging,sizeof(before)));
        CHECK(t->f.state.last.request_owner==(n==6 ? CP_OWNER_UNCERTAIN : n==13 ? CP_OWNER_FREED : CP_OWNER_CALLER));
        CHECK(t->f.frees==(n==13 ? 1u : 0u) && !t->f.sends && !t->f.allocations);
        CHECK(!t->f.state.last.published && !t->f.state.last.reply_pointer);
        release_done(t);
    }
}
static int tracking_info(void *c,void *body,cp_u32 *source,int *bytes)
{
    struct release_fixture *t=c;
    int rc=release_info(c,body,source,bytes);
    if (t->infos==t->info_at && t->info_fault>=10 && t->info_fault<18)
        ((unsigned char *)t->input)[t->info_fault-10]^=1;
    return rc;
}
static int tracking_interrupt(void *c)
{
    struct release_fixture *t=c;
    int rc=release_interrupt(c);
    if (t->interrupts==t->interrupt_at && t->send_action>=10 && t->send_action<22)
        t->f.state.imaging.tracking.work[t->send_action-10]^=1;
    return t->send_action>=10 ? 0 : rc;
}
static void tracking_data_integrity(void)
{
    for (unsigned n=0;n<28;n++) {
        struct release_fixture *t=release_init(1,1);
        struct cp_imaging_state before=t->f.state.imaging;
        void *p=tracking_request(t,0x80000004u); unsigned char raw[8];memcpy(raw,p,8);
        if (n<16) {
            t->transport.message_info=tracking_info;t->info_at=1+n/8;t->info_fault=10+n%8;
        } else {
            t->transport.interrupted=tracking_interrupt;t->interrupt_at=2;t->send_action=10+n-16;
        }
        CHECK(tracking_call(t,p)!=0 && t->f.state.quarantined && !t->f.state.pending);
        CHECK(!memcmp(&before,&t->f.state.imaging,sizeof(before)) && !t->f.frees);
        CHECK(t->f.state.last.raw_bytes==8 && !memcmp(raw,t->f.state.last.raw,8));
        CHECK(t->f.state.last.request_owner==CP_OWNER_CALLER && packet(&t->f,p)->alive);
        release_done(t);
    }
}
static void tracking_before_mp_bind(void)
{
    /* Run 175251: the AP submits 404e before it registers the MP models. Before bind only the
     * two real CAP-table passes are available; the tracking job must still be accepted. */
    static const unsigned char work[12]={1,9,0,0,0,0,0,0,1,0,0,0};
    struct release_fixture *t=release_init(1,0);
    struct cp_imaging_tracking *q=&t->f.state.imaging.tracking;
    stage(&t->f,4);
    CHECK(!t->mp->bound && t->f.state.phase==CP_ENABLED && t->f.state.owner_bound);
    unsigned reads=t->f.reads, frees=t->f.frees, sends=t->f.sends, allocations=t->f.allocations;
    CHECK(!tracking_call(t,tracking_request(t,0x80000004u)));
    CHECK(q->queued==1 && q->work_bytes==12 && q->submitted==1 && !memcmp(q->work,work,12));
    CHECK(q->post_handler_event_pending==1 && !q->dequeued && !q->processed && !q->completed);
    CHECK(t->f.state.imaging.accepted==1 && t->f.state.last.request_owner==CP_OWNER_FREED);
    CHECK(t->f.reads==reads+260 && t->f.frees==frees+1 &&
          t->f.sends==sends && t->f.allocations==allocations);
    CHECK(!t->f.state.quarantined && !t->f.state.pending);
    release_done(t);
}
static void tracking_cases(void)
{ tracking_normal(); tracking_invalid(); tracking_failures(); tracking_data_integrity(); tracking_before_mp_bind(); }
