/* SPDX-License-Identifier: GPL-2.0-only */
/* Mock only native exports/metadata/locks, consume packets with the actual display core. */
static int display_queue(void *c,dc_u32 qid,struct dc_queue *out)
{
    struct cp_queue q; int rc=queue(c,qid,&q);
    out->queued=q.queued; out->async_callbacks=q.async_callbacks; out->broadcast=q.broadcast; out->sync_callback=q.sync_callback;
    return rc;
}
static int display_allocate(void *c,dc_u32 qid,void **out,unsigned n)
{
    struct fixture *f=c;
    if (f->display_reenter) {
        f->display_reenter=0;
        f->display_nested=message(f,CP_DISPLAY_QID,10,0x81cf6123);
        CHECK(cp_dispatch(&f->state,&f->actor,0,CP_DISPLAY_QID,0x81cf6123,f->display_nested,10,&ops,f)==DC_BUSY);
    }
    return allocate(c,qid,out,n);
}
static int display_interrupted(void *c) { return ((struct fixture *)c)->display_fault; }
static const struct dc_ops display_ops={display_queue,display_allocate,set_source,enqueue,release,display_interrupted};
static int display_native(int sync,cp_u32 qid,void *body)
{
    struct fixture *f=display_fixture; struct dc_actor actor;
    CHECK(f && qid==DC_QID);
    if (sync) return DC_BAD;
    if (display_active==f) { f->display_fault=1; return DC_BUSY; }
    CHECK(!pthread_mutex_lock(&f->display_lock));
    display_active=f;
    actor=(struct dc_actor){f->actor.tgid,f->actor.is_im,f->actor.start_time,f->actor.start_boottime,
                           f->actor.self_exec_id,f->actor.leader_cookie,f->actor.mm_cookie};
    int n=body ? (int)word((unsigned char *)body-8) : 0;
    dc_u32 src=body && n>0 ? word((unsigned char *)body-12) : 0;
    int rc=dc_dispatch(&f->display_state,&actor,sync,qid,src,body,n,&display_ops,f);
    display_active=NULL; if (!f->display_state.uncertain) f->display_fault=0;
    CHECK(!pthread_mutex_unlock(&f->display_lock)); return rc;
}
int a7m5_display_control_send(cp_u32 qid,void *body)
{ CHECK(display_fixture); display_fixture->display_calls++; return display_native(0,qid,body); }
int a7m5_display_control_sync_send(cp_u32 qid,void *body)
{ CHECK(display_fixture); display_fixture->display_sync_calls++; return display_native(1,qid,body); }
static int display_export(void *c,cp_u32 qid,void *body)
{
    struct fixture *before=display_fixture; display_fixture=c;
    int rc=a7m5_display_control_send(qid,body); display_fixture=before; return rc;
}
static int display_sync_export(void *c,cp_u32 qid,void *body)
{
    struct fixture *before=display_fixture; display_fixture=c;
    int rc=a7m5_display_control_sync_send(qid,body); display_fixture=before; return rc;
}
static void display_enable(struct fixture *f)
{
    const struct dc_device_info info={640,480,1,0,0,0};
    CHECK(!dc_initialize(&f->display_state,23));
    CHECK(!dc_device_info_configure(&f->display_state,23,&info));
    CHECK(!f->display_state.requests && !f->display_state.commits && !f->display_state.replies);
    CHECK(!cp_display_bind(&f->state,CP_DISPLAY_PROFILE));
}
static const unsigned display_commands[DC_SLOTS]={0x118,0x119,0x11a,0x15c,0x160,0x13f,0x155,0x142,0x11b,0x15b,0x422,0x302,0x421,0x41f,0x165,0x154,0x13a,0x148,0x500,0x144,0x162,0x14c,0x172,0x143,0x41d,0x145,0x301,0x170,0x110,0x14e,0x15d,0x13e,0x14b,0x16a,0x16b,0x16c,0x15f,0x11f,0x120,0x164,0x11e,0x159,0x111,0x15e,0x161,0x404,0x409,0x401,0x402,0x400,0x408,0x405,0x406,0x40a,0x41e,0x131,0x15a,0x128,0x169,0x135};
static const unsigned display_sizes[DC_SLOTS]={22,28,14,10,10,10,10,24,10,10,10,10,10,10,8,10,10,40,10,776,10,20,10,10,10,10,12,10,10,16,10,8,176,10,12,12,10,16,14,10,50,10,36,14,36,12,12,10,10,10,10,14,10,10,10,16,12,20,12,24};
static int display_reply(unsigned slot)
{ return (slot>=DC_REVERSE && slot<=DC_BOOT_SETTING) || slot==DC_DEVICE_INFO_0165 ||
         slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_YUV_LAYOUT_0148 ||
         slot==DC_ASYNC_GATE_0500 || slot==DC_LAYOUT_OPTIONS_0144 || slot==DC_OSD_0162 ||
         slot==DC_OSD_014C || slot==DC_FINDER_HDR_0172 || slot==DC_CONTROL_0143 || slot==DC_CONTROL_041D || slot==DC_MODE_0145 || slot==DC_ADF_PATH_0301 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110 || slot==DC_COLOR_014E || slot==DC_CONTROL_015D || slot==DC_YUV_READ_013E || slot>=DC_FAILED_FIRST; }
static void *display_request(struct fixture *f,unsigned slot)
{
    unsigned n=display_sizes[slot],command=display_commands[slot];
    unsigned char *p=message(f,DC_QID,n,0x81cf6123);
    p16(p,0x200d); p16(p+2,command); p16(p+4,n); p16(p+6,0x8001);
    if (slot==DC_OSD_0162) { p[8]=1; p[9]=0; }
    if (slot==DC_OSD_014C) p[8]=2;
    if (slot==0) { p[8]=3; p[10]=p[20]=1; }
    if (slot==2) { p[8]=1; p[9]=p[11]=14; p[12]=6; }
    if (slot==3) p[8]=5;
    if (slot==4) p[8]=2;
    if (slot==7) { p[11]=p[12]=1; p32(p+16,0x81cf6123); }
    if (slot==8) { p[8]=3; p[9]=8; }
    if (slot==DC_TC_STEPPING_0422 || slot==DC_TC_0302) p[8]=1;
    if (slot==DC_TC_0421 || slot==DC_TC_041F || slot==DC_CONTROL_041D) p[8]=0xf3;
    if (slot==DC_MODE_0145 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110) p[8]=1;
    if (slot==DC_COLOR_014E) { const unsigned char tuple[8]={3,0,1,0,0,0xeb,0x80,0x80};memcpy(p+8,tuple,8); }
    if (slot==DC_OSD_ONOFF_0154) { p[8]=7; p32(p-12,0x81cf614b); }
    if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A) { p[9]=1; p32(p-12,0x81cf614b); }
    if (slot==DC_YUV_LAYOUT_0148) {
        p[8]=7; p[9]=p[10]=1; p16(p+16,640); p16(p+18,480); p[32]=3;
        p32(p-12,0x81cf614c);
    }
    if (slot==DC_ASYNC_GATE_0500) {
        p[8]=1;
        /* Explicit already-bound main-source fixture; no temporary/global reply binding. */
        if (!f->display_state.main_source) f->display_state.main_source=0x81cf6123;
    }
    if (slot==DC_LAYOUT_OPTIONS_0144) {
        /* Public numeric tuples; no original firmware or bank bytes in this fixture. */
        static const unsigned tuple[24][6]={
            {1,2,0,0,640,480},{1,1,0,38,640,404},{1,0,36,0,568,480},{0,4,107,0,426,480},
            {1,5,0,24,640,432},{1,6,0,50,640,380},{1,7,0,50,640,380},{1,3,0,0,0,0},
            {1,2,0,26,640,428},{1,1,0,60,640,360},{0,0,35,26,570,428},{0,4,106,26,428,428},
            {1,5,0,48,640,384},{1,6,0,71,640,338},{1,7,0,71,640,338},{1,3,0,0,0,0},
            {1,2,50,0,540,480},{0,1,50,38,540,404},{1,0,80,0,480,480},{0,4,140,0,360,480},
            {1,5,20,0,600,480},{0,6,50,50,540,380},{0,7,66,50,508,380},{1,3,0,0,0,0}
        };
        for (unsigned row=0;row<24;row++) {
            unsigned char *r=p+8+row*32;
            r[0]=(unsigned char)((1u<<(row/8))|0x10); r[1]=(unsigned char)tuple[row][0];
            r[2]=0xa5; r[3]=(unsigned char)tuple[row][1];
            p16(r+8,640); p16(r+10,480);
            for (unsigned field=0;field<4;field++) p16(r+12+field*2,tuple[row][field+2]);
            r[20]=(unsigned char)(240+row); r[21]=(unsigned char)(0x80+row);
            r[22]=1; r[23]=2; r[24]=(unsigned char)(row%4);
            r[25]=0x55; r[26]=0xaa; r[27]=0xff; p32(r+28,0xffffffffu-row);
        }
    }
    return p;
}
static void display_receiver(struct fixture *f,unsigned slot)
{
    unsigned bytes=slot==DC_DEVICE_INFO_0165 ? 18 : 12, frees=f->frees,receiver_frees=f->receiver_frees;
    dc_u32 destination=slot==DC_PANEL_BRIGHTNESS_SLOPE_013A ? 0x81cf614b :
                       slot==DC_YUV_LAYOUT_0148 ? 0x81cf614c : 0x81cf6123;
    struct packet *p=packet(f,f->enqueued); unsigned char expected[18]={0};
    p16(expected,0x200d); p16(expected+2,display_commands[slot]|0x1000); p16(expected+4,bytes); p16(expected+6,0x8001);
    if (slot==DC_YUV_READ_013E || (slot>=DC_FAILED_FIRST && !dc_fields_owned(display_commands[slot])))memset(expected+8,0xff,4);
    if (slot==DC_DEVICE_INFO_0165) {
        const unsigned char data[10]={0x80,2,0xe0,1,0,0,0,0,1,0};
        struct dc_value value;
        CHECK(!dc_readback(&f->display_state,DC_DEVICE_INFO_0165,&value));
        CHECK(value.known==1 && value.bytes==10 && value.revision==1 && !value.scalar);
        CHECK(!memcmp(value.payload,data,10)); memcpy(expected+8,data,10);
    }
    CHECK(p->bytes==bytes && f->display_state.last.reply_bytes==bytes &&
          p->qid==destination && word((unsigned char *)p->body-12)==DC_QID);
    CHECK(!memcmp(p->body,expected,bytes) && f->display_state.last.reply_owner==DC_RECEIVER);
    p->queued=0; f->enqueued=NULL; CHECK(!release(f,p->qid,p->body)); f->receiver_frees++;
    CHECK(!p->alive && !p->allocation && f->frees==frees+1 && f->receiver_frees==receiver_frees+1);
}
static void display_set(struct fixture *f,unsigned slot)
{
    struct cp_state cp_before=f->state;
    struct dc_value source_before=f->display_state.values[DC_DEVICE_INFO_0165];
    dc_u32 main_before=f->display_state.main_source;
    void *p=display_request(f,slot); unsigned alloc_before=f->allocations,free_before=f->frees,send_before=f->sends;
    if (slot==DC_OSD_ONOFF_0154) f->display_state.values[slot].scalar=0xa5a5a5a5U;
    if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_YUV_LAYOUT_0148)
        memset(&f->display_state.values[slot],0xa5,sizeof(f->display_state.values[slot]));
    unsigned char raw[DC_MAX_REQUEST]; memcpy(raw,p,display_sizes[slot]);
    CHECK(!dispatch(f,0,DC_QID,p));
    CHECK(!memcmp(&cp_before,&f->state,sizeof(cp_before)));
    CHECK(f->display_state.last.committed && f->display_state.last.request_owner==DC_FREED);
    CHECK(f->display_state.last.value_slot==slot && f->display_state.last.value_readback_rc==0);
    CHECK(!memcmp(&source_before,&f->display_state.values[DC_DEVICE_INFO_0165],sizeof(source_before)));
    CHECK(f->frees==free_before+1);
    if ((slot>=DC_TC_STEPPING_0422 && slot<=DC_TC_041F) || slot==DC_OSD_ONOFF_0154 || slot==DC_CONTROL_041D || slot==DC_MODE_0145 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110) {
        struct dc_value value;
        CHECK(!dc_readback(&f->display_state,slot,&value));
        CHECK(value.scalar==(slot==DC_OSD_ONOFF_0154 ? 7U : slot<=DC_TC_0302 || slot==DC_MODE_0145 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110 ? 1U:0xf3U));
        CHECK(f->display_state.last.value_scalar==value.scalar);
        if (slot==DC_OSD_ONOFF_0154) {
            const unsigned char raw[10]={13,32,0x54,1,10,0,1,0x80,7,0};
            CHECK(value.known==1 && value.bytes==2 && value.revision==f->display_state.commits);
            CHECK(value.payload[0]==7 && value.payload[1]==0);
            CHECK(f->display_state.last.source==0x81cf614b && f->display_state.last.raw_bytes==10);
            CHECK(!memcmp(f->display_state.last.raw,raw,10));
            CHECK(f->display_state.main_source==main_before);
        }
    }
    if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_YUV_LAYOUT_0148) {
        struct dc_value value;
        CHECK(!dc_readback(&f->display_state,slot,&value));
        CHECK(value.known==1 && value.bytes==display_sizes[slot]-8 && value.revision==f->display_state.commits && !value.scalar);
        CHECK(!memcmp(value.payload,raw+8,value.bytes));
        CHECK(f->display_state.last.raw_bytes==display_sizes[slot] && !memcmp(f->display_state.last.raw,raw,display_sizes[slot]));
        CHECK(!f->display_state.last.value_scalar && f->display_state.main_source==main_before);
        if (slot==DC_YUV_LAYOUT_0148) CHECK(value.bytes==32 && value.payload[24]==3 && !word(value.payload+28));
        value.payload[0]^=0xff;
        CHECK(!memcmp(f->display_state.values[slot].payload,raw+8,display_sizes[slot]-8));
    }
    if (slot==DC_ASYNC_GATE_0500) {
        const struct dc_async_gate *g=&f->display_state.async_gate;
        CHECK(g->known==1 && g->gate==1 && g->saved_source==0x81cf6123 && g->generation==23);
        CHECK(g->revision==f->display_state.commits && f->display_state.values[slot].scalar==1);
        CHECK(f->display_state.main_source==0x81cf6123 && f->display_state.last.value_scalar==1);
    }
    if (slot==DC_LAYOUT_OPTIONS_0144) {
        const struct dc_layout_options *options=&f->display_state.layout_options;
        CHECK(options->known==1 && options->active<2 && options->bytes==768 && options->records==24);
        CHECK(options->dirty_pending==1 && options->last_input_bytes==776 && options->converted_bytes==768);
        CHECK(options->generation==23 && options->revision==f->display_state.commits);
        CHECK(f->display_state.values[slot].bytes==8 && !f->display_state.values[slot].scalar);
        CHECK(f->display_state.last.bytes==776 && f->display_state.last.raw_bytes==40 &&
              !memcmp(f->display_state.last.raw,raw,40) && f->display_state.main_source==main_before);
        for (unsigned row=0;row<24;row++) for (unsigned offset=0;offset<32;offset++) {
            unsigned char input=raw[8+row*32+offset];
            unsigned char expected=offset==0 ? input&0xef :
                offset==2 || offset==22 || offset==23 || (offset>=25 && offset<=27) ? 0 : input;
            CHECK(options->bank[options->active][row*32+offset]==expected);
        }
    }
    if (display_reply(slot)) display_receiver(f,slot);
    else CHECK(f->allocations==alloc_before && f->sends==send_before && !f->enqueued && !f->display_state.last.reply_bytes);
}
static void display_mixed(void)
{
    {
        struct fixture panel; struct dc_value value; unsigned char expected[14];
        init(&panel); display_enable(&panel);
        struct cp_state cp_before=panel.state;
        unsigned char *body=display_request(&panel,DC_PANEL);
        body[9]=1; body[10]=0;
        p32(body-12,2177851673U); /* Original v49 temporary sender. */
        memcpy(expected,body+8,sizeof(expected));
        panel.display_state.values[DC_PANEL].scalar=0xa5a5a5a5U;
        CHECK(!dispatch(&panel,0,DC_QID,body));
        CHECK(!memcmp(&cp_before,&panel.state,sizeof(cp_before)));
        CHECK(!dc_readback(&panel.display_state,DC_PANEL,&value));
        CHECK(value.scalar==1 && value.bytes==14 && !memcmp(value.payload,expected,14));
        CHECK(panel.display_state.last.value_readback_rc==0 && panel.display_state.last.value_scalar==1);
        CHECK(panel.display_state.last.request_owner==DC_FREED && !panel.display_state.last.published);
        CHECK(!panel.allocations && !panel.sends && panel.frees==1 && !panel.enqueued);
        done(&panel);
    }
    struct fixture f; struct da_lease audio; init(&f); display_enable(&f); hdmi_enable(&f); audio_enable(&f);
    stage(&f,4); audio=dmm_set(&f,0x20,0,0x81cf6147);
    control_set(&f,CP_HDMI_QID,1,0x81cf6147,0);
    for (unsigned slot=0;slot<DC_SLOTS;slot++) {
        display_set(&f,slot);
        if (slot==3) { CHECK(dmm_set(&f,0x2a,audio.handle,0x82826fff).serial==audio.serial); }
        if (slot==5) {
            void *bad=display_request(&f,1); p32((unsigned char *)bad-12,0x81cf7123);
            struct cp_state before=f.state;
            CHECK(dispatch(&f,0,DC_QID,bad)==DC_BAD && packet(&f,bad)->alive);
            CHECK(!memcmp(&before,&f.state,sizeof(before)) && !f.display_state.uncertain);
        }
        if (slot==6) control_set(&f,CP_ADF_QID,1,0x81cf6147,0);
        if (slot==8) CHECK(dmm_set(&f,0x2a,audio.handle,0x82826000).serial==audio.serial);
    }
    CHECK(f.display_state.commits==DC_SLOTS && f.display_state.replies==49 && f.display_calls==DC_SLOTS+1 && !f.display_sync_calls);
    CHECK(f.state.phase==CP_ENABLED && !f.state.quarantined && f.state.last.raw_bytes==40);
    CHECK(f.state.audio.last.raw_bytes==40 && f.state.audio.last.raw[39]==0);
    CHECK(f.state.replies==9 && f.receiver_frees==f.state.replies+f.display_state.replies);
    done(&f);
}
static void display_refusals(void)
{
    struct fixture f; init(&f); void *body=display_request(&f,3);
    CHECK(cp_display_profile_valid(CP_DISPLAY_DISABLED) && cp_display_profile_valid(CP_DISPLAY_PROFILE));
    CHECK(!cp_display_profile_valid(NULL) && !cp_display_profile_valid("display-control-ui-v2"));
    CHECK(!cp_display_bind(&f.state,CP_DISPLAY_DISABLED));
    CHECK(dispatch(&f,0,DC_QID,body)==CP_BAD && !f.display_calls && !f.state.quarantined && packet(&f,body)->alive);
    CHECK(f.state.first_outside.raw_bytes==10); stage(&f,4); done(&f);
    init(&f); display_enable(&f);
    CHECK(cp_display_route(&f.state,1,DC_QID,(void *)1,&ops,&f)==DC_BAD);
    CHECK(f.display_sync_calls==1 && !f.display_state.requests && !f.allocations && !f.frees);
    done(&f);
    init(&f); body=message(&f,DC_QID,40,0x81cf6123); memset(body,0xa6,40);
    p32((unsigned char *)body-8,40);
    CHECK(dispatch(&f,0,DC_QID,body)==CP_BAD && !f.state.quarantined);
    CHECK(f.state.last.raw_bytes==40 && f.state.last.raw[39]==0xa6 && packet(&f,body)->alive);
    done(&f);
    init(&f); CHECK(!dc_initialize(&f.display_state,23)); CHECK(!cp_display_bind(&f.state,CP_DISPLAY_PROFILE));
    body=display_request(&f,DC_DEVICE_INFO_0165);
    struct cp_state before=f.state;
    CHECK(dispatch(&f,0,DC_QID,body)==DC_BUSY && packet(&f,body)->alive);
    CHECK(!memcmp(&before,&f.state,sizeof(before)) && !f.display_state.commits && !f.display_state.uncertain);
    CHECK(!f.display_state.values[DC_DEVICE_INFO_0165].known && !f.enqueued && !f.frees);
    CHECK(f.display_state.last.value_readback_rc==DC_BUSY && f.display_state.last.request_owner==DC_CALLER);
    stage(&f,4); done(&f);
    for (unsigned slot=0;slot<DC_SLOTS;slot++) for (unsigned bad=0;bad<5;bad++) {
        init(&f); display_enable(&f); body=display_request(&f,slot);
        if (bad==0) p32((unsigned char *)body-12,0x81cf7123);
        if (bad==1) ((unsigned char *)body)[6]=0;
        if (bad==2) p16((unsigned char *)body+2,0x7777);
        if (bad==3) f.actor.is_im=0;
        struct cp_state before=f.state;
        CHECK(dispatch(&f,bad==4,DC_QID,body)==DC_BAD);
        CHECK(!memcmp(&before,&f.state,sizeof(before)) && packet(&f,body)->alive && !f.enqueued);
        CHECK(!f.display_state.commits && !f.display_state.uncertain &&
              f.display_state.last.request_owner==(bad==4 ? DC_NONE : DC_CALLER));
        CHECK(bad==4 ? f.display_sync_calls==1 : f.display_calls==1);
        f.actor.is_im=1; stage(&f,4); done(&f);
    }
}
static void display_resource_guards(void)
{
    for (unsigned slot=DC_PANEL_BRIGHTNESS_SLOPE_013A;slot<DC_SLOTS;slot++) {
        if (slot==DC_ASYNC_GATE_0500 || slot==DC_CONTROL_041D) continue;
        for (unsigned mode=0;mode<4;mode++) {
            struct fixture f; init(&f);
            CHECK(!dc_initialize(&f.display_state,23));
            CHECK(!cp_display_bind(&f.state,CP_DISPLAY_PROFILE));
            struct dc_device_info info={640,480,1,0,0,0};
            if (mode==1) memset(&info,0,sizeof(info));
            if (mode==2) { info.panel_width=800; info.panel_height=600; }
            if (mode) CHECK(!dc_device_info_configure(&f.display_state,23,&info));
            if (mode==3) f.display_state.values[DC_DEVICE_INFO_0165].payload[31]=1;
            void *body=display_request(&f,slot);
            struct cp_state parent=f.state; struct dc_value before[DC_SLOTS];
            memcpy(before,f.display_state.values,sizeof(before));
            if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A && mode==2) {
                CHECK(!dispatch(&f,0,DC_QID,body)); display_receiver(&f,slot);
                CHECK(f.display_state.commits==1 && f.receiver_frees==1 && f.frees==2);
            } else {
                CHECK(dispatch(&f,0,DC_QID,body)==DC_BUSY && packet(&f,body)->alive);
                CHECK(!memcmp(f.display_state.values,before,sizeof(before)));
                CHECK(!f.display_state.commits && !f.display_state.owner_bound && !f.display_state.uncertain);
                CHECK(f.display_state.last.request_owner==DC_CALLER && f.display_state.last.value_readback_rc==DC_BUSY);
                CHECK(!f.allocations && !f.sends && !f.frees && !f.receiver_frees && !f.enqueued);
            }
            CHECK(!memcmp(&parent,&f.state,sizeof(parent)));
            CHECK(!memcmp(&before[DC_DEVICE_INFO_0165],&f.display_state.values[DC_DEVICE_INFO_0165],sizeof(before[0])));
            CHECK(!f.display_state.main_source); stage(&f,4); done(&f);
        }
    }
}
static void display_failures(void)
{
    for (unsigned slot=0;slot<DC_SLOTS;slot++) {
        struct fixture f; init(&f); display_enable(&f); display_set(&f,slot);
        struct dc_value before=f.display_state.values[slot]; struct cp_state parent=f.state;
        struct dc_layout_options options=f.display_state.layout_options; struct dc_async_gate gate=f.display_state.async_gate;
        void *body=display_request(&f,slot); f.queue_checks=0;
        if (display_reply(slot)) f.fail_send=1; else f.fail_request_free=1;
        CHECK(dispatch(&f,0,DC_QID,body)!=0);
        CHECK(!memcmp(&before,&f.display_state.values[slot],sizeof(before)) && f.display_state.commits==1);
        CHECK(!memcmp(&options,&f.display_state.layout_options,sizeof(options)) && !memcmp(&gate,&f.display_state.async_gate,sizeof(gate)));
        CHECK(!memcmp(&parent,&f.state,sizeof(parent)) && f.display_state.last.rollback && !f.enqueued);
        CHECK(f.display_state.last.request_owner==(display_reply(slot) ? DC_CALLER : DC_UNRESOLVED));
        f.fail_send=f.fail_request_free=0; stage(&f,4); done(&f);
    }
    for (unsigned slot=0;slot<DC_SLOTS;slot++) if (display_reply(slot)) for (unsigned published=0;published<2;published++) {
        struct fixture f; init(&f); display_enable(&f); hdmi_enable(&f); audio_enable(&f);
        void *body=display_request(&f,slot);
        if (published) f.fail_request_free=1; else f.display_reenter=1;
        CHECK(dispatch(&f,0,DC_QID,body)!=0 && !f.state.quarantined && !f.state.pending);
        if (published) {
            CHECK(f.display_state.last.published && f.display_state.last.request_owner==DC_UNRESOLVED);
            display_receiver(&f,slot);
        } else {
            CHECK(!f.display_state.commits && f.display_state.last.rollback && packet(&f,f.display_nested)->alive);
        }
        f.fail_request_free=0; stage(&f,4); control_set(&f,CP_HDMI_QID,1,0x81cf6147,0);
        dmm_set(&f,0x20,0,0x81cf6147); done(&f);
    }
}
static void *display_thread(void *arg)
{
    struct fixture *f=arg; void *body=display_request(f,3);
    return (void *)(long)dispatch(f,0,DC_QID,body);
}
static void display_lock_boundaries(void)
{
    struct fixture f; pthread_t thread; void *rc;
    init(&f); display_enable(&f);
    /* CP marker may belong to a different service/CPU; frontdoor never takes its lock. */
    f.state.pending=1; display_set(&f,0); CHECK(f.state.pending==1 && !f.state.quarantined); f.state.pending=0;
    CHECK(!pthread_mutex_lock(&f.display_lock));
    CHECK(!pthread_create(&thread,NULL,display_thread,&f));
    CHECK(f.display_state.commits==1 && !f.display_state.uncertain && !f.display_fault);
    CHECK(!pthread_mutex_unlock(&f.display_lock)); CHECK(!pthread_join(thread,&rc));
    CHECK((long)rc==0 && f.display_state.commits==2); display_receiver(&f,3);
    stage(&f,4);
    struct cp_actor owner=f.actor; f.actor.mm_cookie++;
    void *body=display_request(&f,0); CHECK(dispatch(&f,0,DC_QID,body)==DC_BAD && !f.state.quarantined);
    f.actor=owner;
    void *unknown=message(&f,0x90030111,8,0x81cf6123);
    CHECK(dispatch(&f,0,0x90030111,unknown)==CP_BAD && !f.display_state.uncertain && !f.state.quarantined);
    done(&f);
}
static void display_cases(void)
{ display_mixed(); display_refusals(); display_resource_guards(); display_failures(); display_lock_boundaries(); }
