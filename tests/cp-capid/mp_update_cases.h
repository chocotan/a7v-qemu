/* SPDX-License-Identifier: GPL-2.0-only */
static void *update_message(struct fixture *f)
{
    static const unsigned models[]={16,20,21,22,25,26,27};
    static const unsigned sizes[]={628,20,16,24,12,4,16};
    unsigned char *p=message(f,MPS_QID,CP_MP_UPDATE_BYTES,CP_MP_UPDATE_SOURCE);
    unsigned at=8;
    put(p+4,CP_MP_UPDATE_DECLARED_BYTES);
    for (unsigned i=0;i<7;i++) {
        put(p+at,models[i]); put(p+at+4,sizes[i]);
        for (unsigned j=0;j<sizes[i];j++) p[at+8+j]=(unsigned char)(i*31+j);
        at+=8+sizes[i];
    }
    CHECK(at==CP_MP_UPDATE_BYTES);
    return p;
}
static int update_allocate(void *c,cp_u32 qid,void **out,unsigned bytes)
{
    struct fixture *f=c;
    CHECK(qid==CP_MP_UPDATE_DESTINATION && bytes>=12 && bytes<=636);
    f->update_allocations++;
    if (f->update_fail_allocate==(int)f->update_allocations) return -74;
    *out=f->update_alias ? (unsigned char *)f->input+100 : message(f,qid,bytes,0);
    return 0;
}
static int update_info(void *c,void *body,cp_u32 *src,int *bytes)
{
    struct fixture *f=c;
    int rc=info(c,body,src,bytes);
    if (f->update_metadata_fault && body!=f->input && *src==MPS_QID) (*bytes)--;
    return rc;
}
static int update_release(void *c,cp_u32 qid,void *body)
{
    struct fixture *f=c;
    if (qid==CP_MP_UPDATE_DESTINATION) {
        f->update_frees++;
        CHECK(word((unsigned char *)body-12)==MPS_QID);
        CHECK(word(body)!=19 && word(body)!=24);
        if (f->update_fail_free==(int)f->update_frees) return -76;
    }
    return release(c,qid,body);
}
static int update_dispatch(struct fixture *f,void *p,cp_u32 src,int bytes)
{
    struct cp_ops adapter=ops;
    adapter.allocate=update_allocate; adapter.message_info=update_info; adapter.release=update_release;
    f->input=p;
    return cp_dispatch(&f->state,&f->actor,0,MPS_QID,src,p,bytes,&adapter,f);
}
static struct fixture *update_init(void)
{
    struct fixture *f=init();
    CHECK(!dispatch(f,request(f))); consume(f); reset_calls(f);
    return f;
}
static void captured_update(const char *filename)
{
    struct fixture *f=update_init();
    unsigned char original[CP_MP_UPDATE_BYTES];
    FILE *input=fopen(filename,"rb"); CHECK(input);
    CHECK(fread(original,1,sizeof original,input)==sizeof original && fgetc(input)==EOF);
    CHECK(!fclose(input));
    void *body=message(f,MPS_QID,CP_MP_UPDATE_BYTES,CP_MP_UPDATE_SOURCE);
    memcpy(body,original,sizeof original);
    CHECK(!update_dispatch(f,body,CP_MP_UPDATE_SOURCE,CP_MP_UPDATE_BYTES));
    CHECK(f->mp->update.committed==1 && f->update_allocations==7 && f->update_frees==7);
    CHECK(!memcmp(f->mp->update.wire,original,sizeof original));
    CHECK(f->mp->last.external.request_owner==CP_OWNER_FREED);
    done(f);
}
static void update_cases(void)
{
    {
        struct fixture *f=init();
        CHECK(!f->mp->bound && !f->mp->registry.fullsync_flag);
        for (unsigned i=0;i<2;i++) {
            void *body=update_message(f);
            CHECK(!update_dispatch(f,body,CP_MP_UPDATE_SOURCE,CP_MP_UPDATE_BYTES));
            CHECK(f->mp->bound && !f->mp->registry.fullsync_flag);
            CHECK(f->mp->control.current_state==MPC_INIT && f->mp->control.revision==1);
            CHECK(!f->sends && !f->queues && !f->mp->replies);
            CHECK(f->mp->participant_known==(cp_u64)-1 && f->mp->participant_registered==0x1c80u);
            CHECK(f->mp->update.committed==i+1 && f->mp->update.copied_records==7*(i+1));
            CHECK(f->mp->last.external.request_owner==CP_OWNER_FREED);
            CHECK(f->mp->last.flag_before==0 && f->mp->last.flag_after==0);
            CHECK(f->mp->last.state_before==MPC_INIT && f->mp->last.state_after==MPC_INIT);
        }
        CHECK(f->update_allocations==14 && f->update_frees==14);
        CHECK(!dispatch(f,request(f))); consume(f);
        CHECK(f->mp->registry.fullsync_flag==1 && f->mp->control.current_state==MPC_WAIT_FINAL_SCREEN);
        CHECK(f->mp->replies==1 && f->mp->update.committed==2 && !f->mp->quarantined);
        done(f);
    }
    for (unsigned variant=0;variant<4;variant++) {
        struct fixture *f=update_init(); void *body=update_message(f);
        if (variant==1) memset((unsigned char *)body+16,0,628);
        if (variant==2) memset((unsigned char *)body+16,0xff,628);
        if (variant==3) ((unsigned char *)body)[783]^=1;
        struct mps_registry registry=f->mp->registry;
        struct mpc_control control=f->mp->control;
        unsigned char original[CP_MP_UPDATE_BYTES]; memcpy(original,body,sizeof original);
        CHECK(!update_dispatch(f,body,CP_MP_UPDATE_SOURCE,CP_MP_UPDATE_BYTES));
        CHECK(f->update_allocations==7 && f->update_frees==7);
        CHECK(f->mp->update.committed==1 && f->mp->update.copied_records==7 && f->mp->update.consumer_returns==7);
        CHECK(f->mp->update.records_consumed==7 && !f->mp->pending && !f->mp->quarantined);
        CHECK(!memcmp(f->mp->update.wire,original,sizeof original));
        CHECK(!memcmp(&registry,&f->mp->registry,sizeof registry) && !memcmp(&control,&f->mp->control,sizeof control));
        CHECK(f->mp->last.external.request_owner==CP_OWNER_FREED && f->mp->last.internal_owner==CP_OWNER_FREED);
        CHECK(!f->mp->last.external.published && f->mp->replies==1 && !f->sends);
        CHECK(f->mp->internal_frees==8 && f->mp->request_frees==2);
        done(f);
    }
    for (unsigned fault=0;fault<15;fault++) {
        struct fixture *f=update_init(); unsigned char *body=update_message(f);
        if (fault==0) put(body+4,CP_MP_UPDATE_BYTES);
        if (fault==1) put(body+8,19);
        if (fault==2) put(body+12,627);
        if (fault==3) f->actor.self_exec_id++;
        if (fault==4) f->mp->registry.fullsync_flag=0;
        if (fault==5) f->update_fail_allocate=4;
        if (fault==6) f->update_fail_free=3;
        if (fault==7) f->update_metadata_fault=1;
        if (fault==8) f->update_alias=1;
        if (fault==9) f->stop=1;
        if (fault==10) f->mp->participant_known^=(cp_u64)1<<16;
        if (fault==11) f->mp->participant_registered|=(cp_u64)1<<16;
        if (fault==12) f->mp->registry.profile=MPS_SOURCE_INVENTORY;
        if (fault==13) f->mp->control.current_state=MPC_INIT;
        if (fault==14) f->mp->registry.fullsync_flag=2;
        CHECK(update_dispatch(f,body,CP_MP_UPDATE_SOURCE,CP_MP_UPDATE_BYTES)!=0);
        CHECK(f->mp->quarantined && !f->mp->update.committed && packet(f,body)->alive);
        if (fault<=4 || fault>=9) CHECK(!f->update_allocations && !f->update_frees);
        if (fault==5) CHECK(f->mp->update.records_consumed==3 && f->update_frees==3);
        if (fault==6) CHECK(f->mp->update.records_consumed==3 && f->mp->last.internal_owner==CP_OWNER_UNCERTAIN);
        if (fault==7) CHECK(!f->mp->update.records_consumed && f->mp->last.internal_owner==CP_OWNER_FREED);
        if (fault==8) CHECK(!f->mp->update.records_consumed && f->mp->last.allocation_uncertain && !f->update_frees);
        done(f);
    }
}
