/* SPDX-License-Identifier: GPL-2.0-only */
/* Included after imaging_cases.h; reuse its original packet/actor fixture. */
static void *shift_reset_request(struct imaging_fixture *t,cp_u32 cookie)
{
    unsigned char *p=message(&t->f,CP_IMAGING_QID,8,CP_IMAGING_SOURCE);
    p[0]=5;p16(p+2,0x4043);p32(p+4,cookie);return p;
}
static void shift_reset_normal(void)
{
    static const cp_u32 cookies[]={0x80000005u,0,0xffffffffu};
    struct imaging_fixture t;imaging_init(&t,1);
    struct cp_imaging_state before=t.f.state.imaging;
    t.f.state.imaging.word4043.raw=0xa5;
    for (unsigned n=0;n<3;n++) {
        void *p=shift_reset_request(&t,cookies[n]);unsigned char raw[8];memcpy(raw,p,8);
        CHECK(!imaging_send(&t,0,p));
        CHECK(t.f.state.imaging.word4043.known==1 && t.f.state.imaging.word4043.raw==1 && t.f.state.imaging.word4043.revision==n+1);
        CHECK(t.f.state.imaging.accepted==n+1 && t.f.state.imaging.handler_effects==n+1 && t.f.state.imaging.readbacks==2*(n+1));
        CHECK(t.f.state.imaging.common_dirty==1 && t.f.state.imaging.dirty_pending==1 && t.f.state.imaging.dirty_revision==n+1);
        CHECK(!memcmp(&before.word40b8,&t.f.state.imaging.word40b8,sizeof(before.word40b8)) &&
              !memcmp(&before.word402a,&t.f.state.imaging.word402a,sizeof(before.word402a)) &&
              !memcmp(&before.word40af,&t.f.state.imaging.word40af,sizeof(before.word40af)) &&
              !memcmp(&before.block401c,&t.f.state.imaging.block401c,sizeof(before.block401c)) &&
              !memcmp(&before.tracking,&t.f.state.imaging.tracking,sizeof(before.tracking)));
        CHECK(t.f.state.last.command==0x4043 && t.f.state.last.raw_bytes==8 && !memcmp(raw,t.f.state.last.raw,8));
        CHECK(t.f.state.last.request_owner==CP_OWNER_FREED && t.f.state.last.request_free_rc==0 &&
              t.f.state.last.setter_rc==0 && t.f.state.last.readback_rc==0);
        CHECK(!t.f.state.last.published && !t.f.state.last.reply_pointer &&
              t.f.state.last.allocate_rc==CP_NOT_CALLED && t.f.state.last.send_rc==CP_NOT_CALLED);
        CHECK(t.releases==n+1 && t.f.frees==n+1 && t.f.state.request_frees==n+1);
    }
    imaging_no_bus_work(&t);done(&t.f);
}
static void shift_reset_invalid(void)
{
    for (unsigned n=0;n<25;n++) {
        struct imaging_fixture t;imaging_init(&t,1);unsigned char *p=shift_reset_request(&t,0x80000005u);
        if (n==8 || n==9) CHECK(!imaging_send(&t,0,shift_reset_request(&t,0x80000005u)));
        unsigned initial_frees=t.f.frees;
        switch(n) {
        case 0:p[0]=1;break; case 1:p[1]=1;break; case 2:p16(p+2,0x4042);break; case 3:p16(p+2,0x4044);break;
        case 4:p32(p-8,7);break; case 5:p32(p-8,9);break; case 6:p32(p-8,12);break;
        case 7:p32(p-12,CP_IMAGING_SOURCE+1);break; case 8:t.f.actor.self_exec_id++;break;
        case 9:t.f.actor.mm_cookie++;break; case 10:t.f.actor.tgid++;break;
        case 11:t.f.state.imaging.generation++;break; case 12:t.f.state.imaging.instance_generation++;break;
        case 13:t.f.state.imaging.word4043.revision=(cp_u64)-1;break;
        case 14:t.f.state.imaging.dirty_revision=(cp_u64)-1;break;
        case 15:t.f.state.imaging.readbacks=(cp_u64)-2;break;
        case 16:t.f.state.imaging.common_dirty=2;break; case 17:t.f.state.imaging.dirty_pending=1;break;
        case 18:t.f.state.phase=CP_UNBOUND;break; case 19:t.f.state.quarantined=1;break;
        case 20:t.f.state.pending=1;break; case 21:t.transport.message_info=NULL;break;
        case 22:t.transport.interrupted=NULL;break; case 23:t.transport.release=NULL;break;
        case 24:t.f.state.requests=(cp_u64)-1;break;
        }
        struct cp_imaging_state before=t.f.state.imaging;unsigned char raw[8];memcpy(raw,p,8);
        int rc=imaging_send(&t,0,p);
        if (!rc || !t.f.state.quarantined || t.f.state.pending)
            fprintf(stderr,"4043 negative n=%u rc=%d quarantine=%u pending=%u\n",n,rc,t.f.state.quarantined,t.f.state.pending);
        CHECK(rc!=0 && t.f.state.quarantined && t.f.state.pending==(n==20 ? 1u : 0u));
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)) && packet(&t.f,p)->alive);
        { unsigned expect=imaging_raw_expect(p), cmp=expect<sizeof(raw)?expect:sizeof(raw);
          CHECK(t.f.state.last.raw_bytes==expect && !memcmp(raw,t.f.state.last.raw,cmp)); }
        CHECK(t.f.state.last.request_owner==CP_OWNER_CALLER && t.releases==initial_frees && t.f.frees==initial_frees && !t.f.sends && !t.f.allocations);
        CHECK(!t.f.reads && !t.f.writes && !t.f.queue_checks && !t.f.publishes);
        done(&t.f);
    }
}
static void shift_reset_failures(void)
{
    for (unsigned n=0;n<9;n++) {
        struct imaging_fixture t;imaging_init(&t,1);void *p=shift_reset_request(&t,0x80000005u);
        struct cp_imaging_state before=t.f.state.imaging;
        switch(n) {
        case 0:t.metadata_fault=1;break; case 1:t.metadata_at=2;t.metadata_fault=2;break; case 2:t.metadata_at=2;t.metadata_fault=3;break;
        case 3:t.interrupt_at=1;break; case 4:t.interrupt_at=2;break; case 5:t.interrupt_at=3;break;
        case 6:t.f.fail_request_free=1;break; case 7:t.interrupt_at=99;break; case 8:t.reenter_at=2;break;
        }
        CHECK(imaging_send(&t,0,p)!=0 && t.f.state.quarantined && !t.f.state.pending);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)));
        CHECK(t.f.state.last.request_owner==(n==6 ? CP_OWNER_UNCERTAIN : n==7 ? CP_OWNER_FREED : CP_OWNER_CALLER));
        CHECK(t.f.frees==(n==7 ? 1u : 0u) && !t.f.state.last.published && !t.f.state.last.reply_pointer);
        CHECK(t.f.state.last.raw_bytes==8 && t.f.state.last.command==0x4043);
        imaging_no_bus_work(&t);done(&t.f);
    }
}
static void shift_reset_cases(void)
{ shift_reset_normal(); shift_reset_invalid(); shift_reset_failures(); }
