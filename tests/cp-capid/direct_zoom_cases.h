/* SPDX-License-Identifier: GPL-2.0-only */
/* Included after imaging_cases.h; use the same native message/actor fixtures. */
static void *direct_zoom_request(struct imaging_fixture *t,cp_u32 cookie)
{
    unsigned char *p=message(&t->f,CP_IMAGING_QID,8,CP_IMAGING_SOURCE);
    p[0]=5;p16(p+2,0x409c);p32(p+4,cookie);return p;
}
static void direct_zoom_normal(void)
{
    struct imaging_fixture t;imaging_init(&t,1);
    struct cp_imaging_state before=t.f.state.imaging;
    CHECK(t.f.state.imaging.direct_zoom.known==1 && t.f.state.imaging.direct_zoom.raw==0 &&
          t.f.state.imaging.direct_zoom_origin==CP_IMAGING_DIRECT_ZOOM_ORIGIN &&
          t.f.state.imaging.direct_zoom_initial_writes==1 && t.f.state.imaging.direct_zoom_initial_readbacks==1);
    for (unsigned n=0;n<3;n++) {
        if (n==2) t.f.state.imaging.direct_zoom.raw=255;
        cp_u32 cookie=n==0 ? 0x80000008u : n==1 ? 0xffffffffu : 0x12345678u;
        unsigned char *p=direct_zoom_request(&t,cookie);unsigned char raw[8];memcpy(raw,p,8);
        CHECK(!imaging_send(&t,0,p));
        CHECK(t.f.state.imaging.direct_zoom.known==1 && t.f.state.imaging.direct_zoom.raw==(n==2 ? 0u : n+1) &&
              t.f.state.imaging.direct_zoom.revision==n+1 && t.f.state.imaging.dirty_revision==n+1);
        CHECK(t.f.state.imaging.common_dirty==1 && t.f.state.imaging.dirty_pending==1 &&
              t.f.state.imaging.accepted==n+1 && t.f.state.imaging.handler_effects==n+1 && t.f.state.imaging.readbacks==2*(n+1));
        CHECK(t.f.state.last.command==0x409c && t.f.state.last.raw_bytes==8 && !memcmp(raw,t.f.state.last.raw,8));
        CHECK(t.f.state.last.request_owner==CP_OWNER_FREED && t.f.state.last.request_free_rc==0 &&
              t.f.state.last.setter_rc==0 && t.f.state.last.readback_rc==0);
        CHECK(!t.f.state.last.published && !t.f.state.last.reply_pointer && !t.f.state.last.reply_bytes &&
              t.f.state.last.allocate_rc==CP_NOT_CALLED && t.f.state.last.send_rc==CP_NOT_CALLED);
        CHECK(!memcmp(&before.word40b8,&t.f.state.imaging.word40b8,sizeof(before.word40b8)) &&
              !memcmp(&before.word402a,&t.f.state.imaging.word402a,sizeof(before.word402a)) &&
              !memcmp(&before.word40af,&t.f.state.imaging.word40af,sizeof(before.word40af)) &&
              !memcmp(&before.word4043,&t.f.state.imaging.word4043,sizeof(before.word4043)) &&
              !memcmp(&before.block401c,&t.f.state.imaging.block401c,sizeof(before.block401c)) &&
              !memcmp(&before.tracking,&t.f.state.imaging.tracking,sizeof(before.tracking)));
    }
    imaging_no_bus_work(&t);done(&t.f);
}
static void direct_zoom_invalid(void)
{
    for (unsigned n=0;n<18;n++) {
        struct imaging_fixture t;imaging_init(&t,1);unsigned char *p=direct_zoom_request(&t,0x80000008u);
        switch(n) {
        case 0:p[0]=1;break;case 1:p[1]=1;break;case 2:p16(p+2,0x409d);break;
        case 3:p32(p-8,7);break;case 4:p32(p-8,9);break;case 5:p32(p-8,12);break;
        case 6:p32(p-12,CP_IMAGING_SOURCE+1);break;
        case 7:t.f.state.imaging.direct_zoom.known=0;break;
        case 8:t.f.state.imaging.direct_zoom.raw=256;break;
        case 9:t.f.state.imaging.direct_zoom_origin=0;break;
        case 10:t.f.state.imaging.direct_zoom_initial_writes=0;break;
        case 11:t.f.state.imaging.direct_zoom_initial_readbacks=0;break;
        case 12:t.f.state.imaging.direct_zoom.revision=(cp_u64)-1;break;
        case 13:t.f.state.imaging.generation++;break;case 14:t.f.state.imaging.owner=NULL;break;
        case 15:t.transport.message_info=NULL;break;case 16:t.transport.interrupted=NULL;break;case 17:t.transport.release=NULL;break;
        }
        struct cp_imaging_state before=t.f.state.imaging;
        int rc=imaging_send(&t,0,p);
        if (!rc || !t.f.state.quarantined || t.f.state.pending) fprintf(stderr,"409c negative n=%u rc=%d quarantine=%u pending=%u\n",n,rc,t.f.state.quarantined,t.f.state.pending);
        CHECK(rc!=0 && t.f.state.quarantined && !t.f.state.pending);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)) && packet(&t.f,p)->alive);
        CHECK(t.f.state.last.raw_bytes==imaging_raw_expect(p) && t.f.state.last.request_owner==CP_OWNER_CALLER);
        CHECK(!t.releases && !t.f.frees && !t.f.reads && !t.f.writes && !t.f.sends && !t.f.allocations);
        done(&t.f);
    }
}
static void direct_zoom_failures(void)
{
    for (unsigned n=0;n<8;n++) {
        struct imaging_fixture t;imaging_init(&t,1);void *p=direct_zoom_request(&t,0x80000008u);
        struct cp_imaging_state before=t.f.state.imaging;
        switch(n) {
        case 0:t.metadata_fault=1;break;case 1:t.metadata_at=2;t.metadata_fault=2;break;case 2:t.metadata_at=2;t.metadata_fault=3;break;
        case 3:t.interrupt_at=1;break;case 4:t.interrupt_at=2;break;case 5:t.interrupt_at=3;break;
        case 6:t.f.fail_request_free=1;break;case 7:t.reenter_at=2;break;
        }
        CHECK(imaging_send(&t,0,p)!=0 && t.f.state.quarantined && !t.f.state.pending);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)));
        CHECK(t.f.state.last.request_owner==(n==6 ? CP_OWNER_UNCERTAIN : CP_OWNER_CALLER));
        CHECK(t.f.state.last.raw_bytes==8 && t.f.state.last.command==0x409c && !t.f.state.last.published);
        imaging_no_bus_work(&t);done(&t.f);
    }
}
static void direct_zoom_cases(void)
{ direct_zoom_normal(); direct_zoom_invalid(); direct_zoom_failures(); }
