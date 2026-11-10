/* SPDX-License-Identifier: GPL-2.0-only */
static void *callback_4070_request(struct imaging_fixture *t,cp_u32 cookie)
{
    unsigned char *p=message(&t->f,CP_IMAGING_QID,12,CP_IMAGING_SOURCE);
    p[0]=5;p16(p+2,0x4070);p32(p+4,cookie);return p;
}
static void callback_4070_normal(void)
{
    static const cp_u32 descriptor[7]={0xb43d8efu,0,0xb715a05u,0,0,0,0};
    struct imaging_fixture t;imaging_init(&t,1);
    struct cp_imaging_state before=t.f.state.imaging;
    CHECK(t.f.state.imaging.callback.origin==CP_IMAGING_CALLBACK_ORIGIN && !t.f.state.imaging.callback.queued &&
          !t.f.state.imaging.callback.work_bytes && !t.f.state.imaging.callback.submitted);
    memset(t.f.state.imaging.callback.work,0xa5,28);
    unsigned char *p=callback_4070_request(&t,0x80000006u);unsigned char raw[12];memcpy(raw,p,12);
    CHECK(!imaging_send(&t,0,p));
    CHECK(!memcmp(t.f.state.imaging.callback.work,descriptor,28) && t.f.state.imaging.callback.work_bytes==28 &&
          t.f.state.imaging.callback.queued==1 && t.f.state.imaging.callback.submitted==1);
    CHECK(!t.f.state.imaging.callback.dequeued && !t.f.state.imaging.callback.processed &&
          !t.f.state.imaging.callback.completed && t.f.state.imaging.callback.post_handler_event_pending==1);
    CHECK(t.f.state.imaging.common_dirty==1 && t.f.state.imaging.dirty_pending==1 && t.f.state.imaging.dirty_revision==1);
    CHECK(t.f.state.imaging.accepted==1 && t.f.state.imaging.handler_effects==1 && t.f.state.imaging.readbacks==2);
    CHECK(!memcmp(&before.word40b8,&t.f.state.imaging.word40b8,sizeof(before.word40b8)) &&
          !memcmp(&before.word402a,&t.f.state.imaging.word402a,sizeof(before.word402a)) &&
          !memcmp(&before.word40af,&t.f.state.imaging.word40af,sizeof(before.word40af)) &&
          !memcmp(&before.word4043,&t.f.state.imaging.word4043,sizeof(before.word4043)) &&
          !memcmp(&before.direct_zoom,&t.f.state.imaging.direct_zoom,sizeof(before.direct_zoom)) &&
          !memcmp(&before.parameter_mode,&t.f.state.imaging.parameter_mode,sizeof(before.parameter_mode)) &&
          !memcmp(&before.block401c,&t.f.state.imaging.block401c,sizeof(before.block401c)) &&
          !memcmp(&before.tracking,&t.f.state.imaging.tracking,sizeof(before.tracking)));
    CHECK(t.f.state.last.command==0x4070 && t.f.state.last.raw_bytes==12 && !memcmp(raw,t.f.state.last.raw,12) &&
          t.f.state.last.request_owner==CP_OWNER_FREED && t.f.state.last.request_free_rc==0);
    CHECK(!t.f.state.last.published && !t.f.state.last.reply_pointer && t.f.state.last.allocate_rc==CP_NOT_CALLED && t.f.state.last.send_rc==CP_NOT_CALLED);
    void *second=callback_4070_request(&t,0x8000000au);
    struct cp_imaging_callback pending=t.f.state.imaging.callback;
    CHECK(imaging_send(&t,0,second)==CP_BUSY && t.f.state.quarantined && !memcmp(&pending,&t.f.state.imaging.callback,sizeof(pending)));
    CHECK(t.f.state.last.request_owner==CP_OWNER_CALLER && packet(&t.f,second)->alive && t.f.frees==1);
    imaging_no_bus_work(&t);done(&t.f);
}
static void callback_4070_invalid(void)
{
    for (unsigned n=0;n<22;n++) {
        struct imaging_fixture t;imaging_init(&t,1);unsigned char *p=callback_4070_request(&t,0x80000006u);
        switch(n) {
        case 0:p[0]=1;break;case 1:p[1]=1;break;case 2:p16(p+2,0x4071);break;
        case 3:p32(p-8,11);break;case 4:p32(p-8,13);break;case 5:p32(p-8,8);break;
        case 6:p32(p-12,CP_IMAGING_SOURCE+1);break;case 7:p[8]=1;break;case 8:p[11]=1;break;
        case 9:t.f.state.imaging.callback.origin=0;break;case 10:t.f.state.imaging.callback.queued=2;break;
        case 11:t.f.state.imaging.callback.dequeued=1;break;case 12:t.f.state.imaging.callback.processed=1;break;
        case 13:t.f.state.imaging.callback.completed=1;break;case 14:t.f.state.imaging.callback.post_handler_event_pending=2;break;
        case 15:t.f.state.imaging.callback.post_handler_event_pending=1;break;
        case 16:t.f.state.imaging.callback.submitted=(cp_u64)-1;break;
        case 17:t.f.state.imaging.callback.work_bytes=1;break;
        case 18:t.f.state.imaging.generation++;break;case 19:t.f.actor.tgid++;break;
        case 20:t.transport.message_info=NULL;break;case 21:t.transport.interrupted=NULL;break;
        }
        struct cp_imaging_state before=t.f.state.imaging;
        CHECK(imaging_send(&t,0,p)!=0 && t.f.state.quarantined && !t.f.state.pending);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)) && packet(&t.f,p)->alive);
        CHECK(t.f.state.last.raw_bytes==imaging_raw_expect(p) && t.f.state.last.request_owner==CP_OWNER_CALLER);
        CHECK(!t.releases && !t.f.frees && !t.f.sends && !t.f.allocations);done(&t.f);
    }
}
static void callback_4070_failures(void)
{
    for (unsigned n=0;n<9;n++) {
        struct imaging_fixture t;imaging_init(&t,1);unsigned char *p=callback_4070_request(&t,0x80000006u);
        struct cp_imaging_state before=t.f.state.imaging;
        switch(n) {
        case 0:t.metadata_fault=1;break;case 1:t.metadata_at=2;t.metadata_fault=2;break;case 2:t.metadata_at=2;t.metadata_fault=3;break;
        case 3:t.interrupt_at=1;break;case 4:t.interrupt_at=2;break;case 5:t.interrupt_at=3;break;
        case 6:t.f.fail_request_free=1;break;case 7:t.reenter_at=2;break;
        case 8:t.mutate_body=p;t.mutate_byte=11;t.mutate_at=3;break;
        }
        CHECK(imaging_send(&t,0,p)!=0 && t.f.state.quarantined && !t.f.state.pending);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)));
        CHECK(t.f.state.last.request_owner==(n==6 ? CP_OWNER_UNCERTAIN : CP_OWNER_CALLER));
        CHECK(t.f.state.last.command==0x4070 && t.f.state.last.raw_bytes==12 && !t.f.state.last.published);
        imaging_no_bus_work(&t);done(&t.f);
    }
}
static void callback_4070_cases(void)
{ callback_4070_normal(); callback_4070_invalid(); callback_4070_failures(); }
