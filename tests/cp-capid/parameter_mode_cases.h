/* SPDX-License-Identifier: GPL-2.0-only */
static void *parameter_mode_request(struct imaging_fixture *t,cp_u32 cookie)
{
    unsigned char *p=message(&t->f,CP_IMAGING_QID,32,CP_IMAGING_SOURCE);
    p[0]=5;p16(p+2,0x4028);p32(p+4,cookie);return p;
}
static void parameter_mode_normal(void)
{
    struct imaging_fixture t;imaging_init(&t,1);
    struct cp_imaging_state before=t.f.state.imaging;
    CHECK(t.f.state.imaging.parameter_mode.known==1 && t.f.state.imaging.parameter_mode.raw==1 &&
          t.f.state.imaging.parameter_mode_origin==CP_IMAGING_PARAMETER_MODE_ORIGIN &&
          t.f.state.imaging.parameter_mode_initial_writes==1 && t.f.state.imaging.parameter_mode_initial_readbacks==1);
    for (unsigned n=0;n<3;n++) {
        cp_u32 cookie=n==0 ? 0x80000007u : n==1 ? 0 : 0xffffffffu;
        unsigned char *p=parameter_mode_request(&t,cookie);unsigned char raw[32];memcpy(raw,p,32);
        CHECK(!imaging_send(&t,0,p));
        CHECK(t.f.state.imaging.parameter_mode.known==1 && t.f.state.imaging.parameter_mode.raw==1 && t.f.state.imaging.parameter_mode.revision==n+1);
        CHECK(t.f.state.imaging.common_dirty==1 && t.f.state.imaging.dirty_pending==1 && t.f.state.imaging.dirty_revision==n+1);
        CHECK(t.f.state.imaging.accepted==n+1 && t.f.state.imaging.handler_effects==n+1 && t.f.state.imaging.readbacks==2*(n+1));
        CHECK(t.f.state.last.command==0x4028 && t.f.state.last.raw_bytes==32 && !memcmp(raw,t.f.state.last.raw,32));
        CHECK(t.f.state.last.request_owner==CP_OWNER_FREED && t.f.state.last.request_free_rc==0 && t.f.state.last.readback_rc==0);
        CHECK(!t.f.state.last.published && !t.f.state.last.reply_pointer && t.f.state.last.allocate_rc==CP_NOT_CALLED && t.f.state.last.send_rc==CP_NOT_CALLED);
        CHECK(!memcmp(&before.word40b8,&t.f.state.imaging.word40b8,sizeof(before.word40b8)) &&
              !memcmp(&before.word402a,&t.f.state.imaging.word402a,sizeof(before.word402a)) &&
              !memcmp(&before.word40af,&t.f.state.imaging.word40af,sizeof(before.word40af)) &&
              !memcmp(&before.word4043,&t.f.state.imaging.word4043,sizeof(before.word4043)) &&
              !memcmp(&before.direct_zoom,&t.f.state.imaging.direct_zoom,sizeof(before.direct_zoom)) &&
              !memcmp(&before.block401c,&t.f.state.imaging.block401c,sizeof(before.block401c)) &&
              !memcmp(&before.tracking,&t.f.state.imaging.tracking,sizeof(before.tracking)) &&
              !memcmp(&before.callback,&t.f.state.imaging.callback,sizeof(before.callback)));
    }
    imaging_no_bus_work(&t);done(&t.f);
}
static void parameter_mode_invalid(void)
{
    for (unsigned n=0;n<38;n++) {
        struct imaging_fixture t;imaging_init(&t,1);unsigned char *p=parameter_mode_request(&t,0x80000007u);
        if (n<24) p[8+n]=1;
        else switch(n-24) {
        case 0:p32(p-8,31);break;case 1:p32(p-8,33);break;case 2:p32(p-8,12);break;
        case 3:p[0]=1;break;case 4:p[1]=1;break;case 5:p16(p+2,0x4029);break;
        case 6:p32(p-12,CP_IMAGING_SOURCE+1);break;
        case 7:t.f.state.imaging.parameter_mode.known=0;break;case 8:t.f.state.imaging.parameter_mode.raw=0;break;
        case 9:t.f.state.imaging.parameter_mode.raw=2;break;case 10:t.f.state.imaging.parameter_mode_origin=0;break;
        case 11:t.f.state.imaging.parameter_mode_initial_writes=0;break;case 12:t.f.state.imaging.parameter_mode_initial_readbacks=0;break;
        case 13:t.f.state.imaging.parameter_mode.revision=(cp_u64)-1;break;
        }
        struct cp_imaging_state before=t.f.state.imaging;unsigned char raw[32];memcpy(raw,p,32);
        int rc=imaging_send(&t,0,p);
        if (!rc || !t.f.state.quarantined || t.f.state.pending) fprintf(stderr,"4028 negative n=%u rc=%d quarantine=%u pending=%u\n",n,rc,t.f.state.quarantined,t.f.state.pending);
        CHECK(rc!=0 && t.f.state.quarantined && !t.f.state.pending);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)) && packet(&t.f,p)->alive);
        CHECK(t.f.state.last.raw_bytes==imaging_raw_expect(p) && t.f.state.last.request_owner==CP_OWNER_CALLER);
        CHECK(!t.releases && !t.f.frees && !t.f.sends && !t.f.allocations);done(&t.f);
    }
}
static void parameter_mode_failures(void)
{
    for (unsigned n=0;n<10;n++) {
        struct imaging_fixture t;imaging_init(&t,1);unsigned char *p=parameter_mode_request(&t,0x80000007u);
        struct cp_imaging_state before=t.f.state.imaging;
        switch(n) {
        case 0:t.metadata_fault=1;break;case 1:t.metadata_at=2;t.metadata_fault=2;break;case 2:t.metadata_at=2;t.metadata_fault=3;break;
        case 3:t.interrupt_at=1;break;case 4:t.interrupt_at=2;break;case 5:t.interrupt_at=3;break;
        case 6:t.f.fail_request_free=1;break;case 7:t.reenter_at=2;break;
        case 8:case 9:t.mutate_body=p;t.mutate_byte=31;t.mutate_at=n==8 ? 1 : 3;break;
        }
        CHECK(imaging_send(&t,0,p)!=0 && t.f.state.quarantined && !t.f.state.pending);
        CHECK(!memcmp(&before,&t.f.state.imaging,sizeof(before)));
        CHECK(t.f.state.last.request_owner==(n==6 ? CP_OWNER_UNCERTAIN : CP_OWNER_CALLER));
        CHECK(t.f.state.last.command==0x4028 && t.f.state.last.raw_bytes==32 && !t.f.state.last.published);
        imaging_no_bus_work(&t);done(&t.f);
    }
}
static void parameter_mode_cases(void)
{ parameter_mode_normal(); parameter_mode_invalid(); parameter_mode_failures(); }
