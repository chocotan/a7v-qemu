/* SPDX-License-Identifier: GPL-2.0-only */
/* Same CP transport fixture and shared memfd backing; addresses are host labels. */
static void audio_prepare(struct fixture *f)
{
    f->audio_fd=memfd_create("cp-audio-real-ddr",MFD_CLOEXEC); CHECK(f->audio_fd>=0);
    CHECK(!ftruncate(f->audio_fd,DA_RESERVED));
    f->audio_view=mmap(NULL,DA_RESERVED,PROT_READ|PROT_WRITE,MAP_SHARED,f->audio_fd,0);
    f->audio_alias=mmap(NULL,DA_RESERVED,PROT_READ|PROT_WRITE,MAP_SHARED,f->audio_fd,0);
    CHECK(f->audio_view!=MAP_FAILED && f->audio_alias!=MAP_FAILED);
    CHECK(!da_initialize(&f->audio_state,19,DA_MODEL,0,audio_fixture_base,DA_RESERVED,NULL,0));
}
static void audio_enable(struct fixture *f)
{
    audio_prepare(f); CHECK(!cp_dmm_bind(&f->state,DA_MODEL,&ops,f));
    CHECK(f->state.audio.enabled && f->state.audio.identity.instance==f->audio_state.instance);
}
static void *dmm_request(struct fixture *f,unsigned opcode,cp_u32 handle,cp_u32 src)
{
    unsigned char *body=message(f,DA_QID,40,src);
    p16(body,opcode);
    if (opcode==0x20) { p32(body+4,DA_UNIT); p32(body+12,0xffffffffu); p16(body+22,1); }
    else p32(body+8,handle);
    return body;
}
static void dmm_receiver(struct fixture *f,unsigned opcode,cp_u32 src)
{
    struct packet *p=packet(f,f->enqueued); unsigned char expected[40]={0};
    struct da_lease *lease=&f->state.audio.last.lease;
    CHECK(p->qid==src && p->bytes==40 && p->queued && word((unsigned char *)p->body-12)==DA_QID);
    CHECK(f->state.last.published && f->state.last.reply_owner==CP_OWNER_AP_QUEUE && f->state.last.command==opcode);
    p16(expected,opcode|0x8000u); p16(expected+8,1); p32(expected+12,lease->handle);
    p32(expected+16,DA_UNIT); p64(expected+24,lease->physical); p32(expected+32,DA_BYTES);
    CHECK(!memcmp(p->body,expected,40));
    p->queued=0; f->enqueued=NULL; CHECK(!release(f,src,p->body)); f->receiver_frees++;
}
static struct da_lease dmm_set(struct fixture *f,unsigned op,cp_u32 h,cp_u32 src)
{
    void *body=dmm_request(f,op,h,src);
    CHECK(!dispatch(f,0,DA_QID,body));
    CHECK(f->state.last.raw_bytes==40 && f->state.last.request_owner==CP_OWNER_FREED && !f->state.quarantined);
    dmm_receiver(f,op,src); return f->state.audio.last.lease;
}
static void dmm_normal(void)
{
    struct fixture f; struct da_lease first,second; unsigned char cap[20];
    init(&f); hdmi_enable(&f); audio_enable(&f); stage(&f,4);
    control_set(&f,CP_ADF_QID,1,0x81cf6147,0);
    control_set(&f,CP_HDMI_QID,1,0x81cf6147,0);
    memcpy(cap,f.alias+f.offset,20);
    first=dmm_set(&f,0x20,0,0x81cf6147);
    f.audio_alias[DA_BYTES+DA_EXTRA-1]=0xa9;
    CHECK(!memcmp(&first,&f.audio_state.slot[0].lease,sizeof(first)) && first.physical==f.audio_state.base);
    CHECK(dmm_set(&f,0x2a,first.handle,0x82826000).serial==first.serial);
    CHECK(dmm_set(&f,0x2a,first.handle,0x82826fff).serial==first.serial);
    CHECK(f.audio_maps==1 && !f.audio_unmaps && f.audio_view[DA_BYTES+DA_EXTRA-1]==0xa9);
    second=dmm_set(&f,0x20,0,0x81cf6001);
    CHECK(second.physical==f.audio_state.base+DA_VIEW && second.handle!=first.handle);
    CHECK(dmm_set(&f,0x2a,second.handle,0x82826a57).serial==second.serial);
    CHECK(f.state.phase==CP_ENABLED && !memcmp(cap,f.alias+f.offset,20));
    CHECK(f.state.hdmi.shared.raw_premium==1 && f.state.hdmi.adf.format==1);
    CHECK(f.state.request_frees==11 && f.state.replies==11 && f.receiver_frees==11);
    CHECK(f.audio_state.replies==5 && f.audio_state.request_frees==5 && f.audio_maps==2);
    done(&f);
}
static void dmm_profile_identity(void)
{
    struct fixture f;
    CHECK(cp_dmm_profile_valid(CP_DMM_DISABLED) && cp_dmm_profile_valid(DA_MODEL));
    CHECK(!cp_dmm_profile_valid(NULL) && !cp_dmm_profile_valid("functional-audio"));
    init(&f); CHECK(!cp_dmm_bind(&f.state,CP_DMM_DISABLED,NULL,NULL));
    CHECK(!f.state.audio.enabled && !f.audio_identity_calls);
    void *body=dmm_request(&f,0x20,0,0x81cf6147);
    CHECK(dispatch(&f,0,DA_QID,body)==CP_BAD && !f.state.quarantined && !f.allocations);
    CHECK(packet(&f,body)->alive && f.state.first_outside.raw_bytes==40);
    done(&f);
    for (unsigned n=1;n<=17;n++) {
        if (n==11) continue; /* A fresh nonzero instance is valid at bind. */
        init(&f); audio_prepare(&f); f.audio_identity_fault=(int)n;
        CHECK(cp_dmm_bind(&f.state,DA_MODEL,&ops,&f)!=0 && !f.state.audio.enabled);
        CHECK(!f.audio_maps && !f.allocations); done(&f);
    }
    for (unsigned n=1;n<=18;n++) {
        init(&f); audio_enable(&f); f.audio_identity_fault=(int)n;
        body=dmm_request(&f,0x20,0,0x81cf6147);
        CHECK(dispatch(&f,0,DA_QID,body)!=0 && f.state.quarantined);
        CHECK(!f.audio_maps && !f.allocations && packet(&f,body)->alive); done(&f);
    }
}
static void dmm_invalid(void)
{
    for (unsigned n=0;n<17;n++) {
        struct fixture f; struct da_lease lease; unsigned char before[40]; cp_u32 src=0x82826147;
        init(&f); audio_enable(&f); lease=dmm_set(&f,0x20,0,0x81cf6147);
        unsigned char *body=dmm_request(&f,0x2a,lease.handle,src); int sync=0;
        switch (n) {
        case 0:p32(body+8,lease.handle^0xc00);break;
        case 1:p32(body+8,0x8401);break;
        case 2:p32(body-12,0x81cf6147);break;
        case 3:p32(body-12,0x82825fff);break;
        case 4:p32(body-12,0x82827000);break;
        case 5:body[39]=1;break;
        case 6:p32(body+4,DA_UNIT);break;
        case 7:p32(body+12,0xffffffffu);break;
        case 8:p16(body+22,1);break;
        case 9:p32(body-8,36);break;
        case 10:sync=1;break;
        case 11:f.actor.mm_cookie++;break;
        case 12:p32(body+8,lease.handle|0x10000u);break;
        case 13:p16(body,0x21);break;
        case 14:p16(body,0x22);break;
        case 15:p16(body,0x802a);break;
        case 16:f.audio_state.slot[0].published=0;break;
        }
        memcpy(before,body,40);
        CHECK(dispatch(&f,sync,DA_QID,body)!=0 && f.state.quarantined);
        CHECK(!f.enqueued && packet(&f,body)->alive && !memcmp(body,before,40));
        CHECK(f.state.last.request_owner==CP_OWNER_CALLER && f.audio_maps==1 && !f.audio_unmaps);
        CHECK(f.audio_state.slot[0].active && f.audio_state.slot[0].lease.serial==lease.serial);
        done(&f);
    }
    for (unsigned tail=36;tail<40;tail++) {
        struct fixture f; init(&f); audio_enable(&f);
        unsigned char *body=dmm_request(&f,0x20,0,0x81cf6147); body[tail]=0x7a;
        CHECK(dispatch(&f,0,DA_QID,body)==DA_BAD && !f.audio_maps && packet(&f,body)->alive);
        CHECK(f.state.last.raw_bytes==40 && f.state.last.raw[tail]==0x7a); done(&f);
    }
}
static void dmm_failures(void)
{
    for (unsigned query_op=0;query_op<2;query_op++) for (unsigned n=0;n<10;n++) {
        struct fixture f; struct da_lease lease={0}; cp_u32 src=query_op ? 0x82826a57 : 0x81cf6147;
        init(&f); hdmi_enable(&f); audio_enable(&f);
        if (query_op) lease=dmm_set(&f,0x20,0,0x81cf6147);
        unsigned op=query_op ? 0x2a : 0x20;
        void *body=dmm_request(&f,op,lease.handle,src);
        f.queue_checks=0;
        switch (n) {
        case 0:f.fail_allocate=1;break; case 1:f.null_allocate=1;break;
        case 2:f.bad_queue=1;break; case 3:f.bad_queue=2;break;
        case 4:f.fail_send=1;break; case 5:f.fail_send=1;f.fail_reply_free=1;break;
        case 6:f.fail_request_free=1;break; case 7:f.reenter=1;break;
        case 8:f.reenter_before=1;break; case 9:f.fail_send=1;f.audio_unmap_error=-91;break;
        }
        CHECK(dispatch(&f,0,DA_QID,body)!=0 && f.state.quarantined && !f.state.pending);
        if (n==6 || n==7) {
            CHECK(f.state.last.published && f.audio_state.slot[0].published && !f.audio_unmaps);
            CHECK(f.state.last.request_owner==(n==6 ? CP_OWNER_PROVIDER : CP_OWNER_FREED));
            dmm_receiver(&f,op,src);
        } else {
            CHECK(!f.state.last.published && !f.enqueued && packet(&f,body)->alive);
            CHECK(f.state.last.request_owner==CP_OWNER_CALLER);
            if (query_op) CHECK(f.audio_state.slot[0].active && f.audio_state.slot[0].published && !f.audio_unmaps);
            if (!query_op && (n==5 || n==9)) CHECK(f.audio_state.slot[0].active && !f.audio_state.slot[0].published);
        }
        CHECK(f.state.phase==CP_BOUND && !f.state.lease_published && !f.state.hdmi.commits);
        done(&f);
    }
}
static void dmm_cases(void)
{
    static const da_u64 bases[]={0x2c0123000ULL,DA_DDR_BEGIN,DA_DDR_END-DA_RESERVED};
    dmm_profile_identity(); dmm_invalid(); dmm_failures();
    for (unsigned i=0;i<sizeof(bases)/sizeof(bases[0]);i++) { audio_fixture_base=bases[i]; dmm_normal(); }
}
