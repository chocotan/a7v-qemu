/* SPDX-License-Identifier: GPL-2.0-only */
static const cp_u32 cold_test_words[9]={2,1,2,0,1,0,0,0,0};
static int cold_queue(void *c,cp_u32 qid,struct cp_queue *out)
{
    if (qid!=CP_COLD_DESTINATION) return queue(c,qid,out);
    memset(out,0,sizeof(*out)); out->async_callbacks=1;
    return 0;
}
static int cold_allocate(void *c,cp_u32 qid,void **out,unsigned bytes)
{
    struct fixture *f=c;
    if (qid==CP_COLD_DESTINATION || qid==CP_COLD_RESET_DESTINATION) {
        f->cold_allocations++;
        if (f->cold_fail_alloc_at==(int)f->cold_allocations) return -74;
    }
    return allocate(c,qid,out,bytes);
}
static int cold_enqueue(void *c,cp_u32 qid,void *body)
{
    struct fixture *f=c;
    struct packet *p;
    if (qid!=CP_COLD_DESTINATION) return enqueue(c,qid,body);
    p=packet(f,body); CHECK(p->qid==qid && !p->queued && !f->cold_enqueued);
    CHECK(f->state.cold.reset_queued && !f->state.cold.reset_completed);
    if (f->cold_fail_send) return -75;
    p->queued=1; f->cold_enqueued=body;
    return 0;
}
static int cold_message_info(void *c,void *body,cp_u32 *source,int *bytes)
{
    struct fixture *f=c;
    struct packet *p=packet(f,body);
    *source=word((unsigned char *)body-12); *bytes=(int)p->bytes;
    if (f->cold_metadata_fault==1) (*source)++;
    if (f->cold_metadata_fault==2) (*bytes)--;
    return 0;
}
static int cold_release(void *c,cp_u32 qid,void *body)
{
    struct fixture *f=c;
    if (qid==CP_COLD_DESTINATION && f->cold_fail_cleanup) return -77;
    return release(c,qid,body);
}
static struct cp_ops cold_ops(void)
{
    struct cp_ops out=ops;
    out.queue=cold_queue; out.allocate=cold_allocate; out.send=cold_enqueue;
    out.message_info=cold_message_info; out.release=cold_release;
    return out;
}
static void cold_begin(struct fixture *f)
{
    init(f);
    CHECK(!cp_hdmi_create(&f->state,CP_HDMI_PROFILE));
    CHECK(!cp_cold_create(&f->state,CP_COLD_PROFILE,cold_test_words,9));
    CHECK(f->state.cold.enabled && !f->state.cold.attempted);
    stage(f,3);
}
static void cold_enable(struct fixture *f)
{
    struct cp_ops o=cold_ops();
    void *body=request(f,0x1002);
    CHECK(!cp_dispatch(&f->state,&f->actor,0,CP_QID,0x80306abcu,body,24,&o,f));
    receiver(f,0x1002);
    CHECK(f->state.phase==CP_ENABLED && !f->state.quarantined);
}
static void cold_cases(void)
{
    struct fixture f;
    struct cp_ops o=cold_ops();
    CHECK(cp_cold_parameters_valid(CP_COLD_DISABLED,NULL,0));
    CHECK(!cp_cold_parameters_valid(CP_COLD_DISABLED,cold_test_words,9));
    CHECK(!cp_cold_parameters_valid(NULL,cold_test_words,9));
    CHECK(!cp_cold_parameters_valid("wrong",cold_test_words,9));
    for (unsigned i=0;i<9;i++) {
        cp_u32 words[9]; memcpy(words,cold_test_words,sizeof words); words[i]^=1;
        CHECK(!cp_cold_parameters_valid(CP_COLD_PROFILE,words,9));
    }
    for (unsigned count=0;count<11;count++)
        CHECK(cp_cold_parameters_valid(CP_COLD_PROFILE,cold_test_words,count)==(count==9));
    cold_begin(&f);
    CHECK(cp_cold_after_cap_enable(&f.state,&f.actor,&o,&f)==CP_BAD);
    CHECK(!f.state.cold.attempted && !f.cold_allocations);
    cold_enable(&f);
    CHECK(f.state.cold.reset_queued && !f.state.cold.reset_completed);
    CHECK(f.state.cold.reset_owner==CP_OWNER_PROVIDER && f.state.cold.notification_owner==CP_OWNER_AP_QUEUE);
    CHECK(f.state.cold.notification_enqueued && f.state.cold.notifications==1 && f.cold_allocations==2);
    {
        void *reset=(void *)(unsigned long)f.state.cold.reset_pointer;
        void *notice=f.cold_enqueued;
        struct packet *p=packet(&f,notice);
        static const unsigned char reset_bytes[12]={5,0,0x3e,0x40,0,0,0,0,0,0,0,0};
        static const unsigned char notice_bytes[12]={6,0,0xa3,0x20,0,0,0,0,0,0,0,0};
        CHECK(packet(&f,reset)->qid==CP_COLD_RESET_DESTINATION);
        CHECK(!memcmp(reset,reset_bytes,12) && word((unsigned char *)reset-12)==CP_COLD_SOURCE);
        CHECK(p->qid==CP_COLD_DESTINATION && p->bytes==12 && word((unsigned char *)notice-12)==CP_COLD_SOURCE);
        CHECK(!memcmp(notice,notice_bytes,12));
        CHECK(!cp_cold_after_cap_enable(&f.state,&f.actor,&o,&f) && f.cold_allocations==2);
        p->queued=0; f.cold_enqueued=NULL; CHECK(!release(&f,CP_COLD_DESTINATION,notice));
        CHECK(packet(&f,reset)->alive && f.state.cold.reset_completed==0);
    }
    {
        struct cp_actor alien=f.actor; alien.self_exec_id++;
        CHECK(cp_cold_after_cap_enable(&f.state,&alien,&o,&f)==CP_BAD);
        CHECK(f.cold_allocations==2);
    }
    done(&f);
    for (unsigned fault=0;fault<6;fault++) {
        cold_begin(&f);
        if (fault<2) f.cold_fail_alloc_at=(int)fault+1;
        if (fault==2) f.cold_fail_send=1;
        if (fault==3) f.cold_metadata_fault=1;
        if (fault==4) f.cold_metadata_fault=2;
        if (fault==5) { f.cold_fail_send=1; f.cold_fail_cleanup=1; }
        cold_enable(&f);
        CHECK(f.state.cold.quarantined && f.state.cold.error && !f.state.cold.notification_enqueued);
        CHECK(!f.state.cold.reset_completed && !f.cold_enqueued);
        CHECK(cp_cold_after_cap_enable(&f.state,&f.actor,&o,&f)==f.state.cold.error);
        if (fault==1 || fault==2 || fault==5)
            CHECK(f.state.cold.reset_queued && f.state.cold.reset_owner==CP_OWNER_PROVIDER);
        if (fault==0) CHECK(!f.state.cold.reset_queued && f.state.cold.reset_pointer==0);
        if (fault==3 || fault==4) CHECK(!f.state.cold.reset_queued && f.state.cold.reset_owner==CP_OWNER_FREED);
        if (fault==2) CHECK(f.state.cold.notification_owner==CP_OWNER_FREED);
        if (fault==5) CHECK(f.state.cold.notification_owner==CP_OWNER_UNCERTAIN);
        done(&f);
    }
}
