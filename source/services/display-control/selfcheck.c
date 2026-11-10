/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <pthread.h>
#include <stdatomic.h>
#include "core.h"

static _Atomic unsigned assertions;
static unsigned transactions;
#define CHECK(x) do { assertions++; if (!(x)) { fprintf(stderr,"CHECK failed line %d: %s\n",__LINE__,#x); abort(); } } while (0)
static const struct dc_device_info fixture_info={640,480,1,0,0,0};
static const unsigned char fixture_info_raw[10]={0x80,2,0xe0,1,0,0,0,0,1,0};
struct mock {
    struct dc_state *state;
    struct dc_actor actor;
    unsigned char *request;
    unsigned char reply[18],queued[18];
    unsigned queue_calls,allocs,sends,request_frees,reply_frees,source_calls;
    int queue_failure_at,queue_rc,allocate_rc,allocate_null,allocate_alias,send_rc,request_free_rc,reply_free_rc;
    int interrupt_at,interrupt_calls,reenter,interrupt_reenter,reentry_rc,reentry_fault;
    int corrupt_bank,corrupt_tail,corrupt_metadata,corrupt_gate,queue_shape,mutate_request,corrupt_fields;
    unsigned queue_failure_waiters;
    dc_u32 reply_qid,reply_source;
    unsigned reply_bytes;
};
static struct dc_actor actor(void)
{ struct dc_actor a={0}; a.tgid=(dc_u32)getpid(); a.is_im=1; a.start_time=1; a.start_boottime=2;
  a.exec_id=3; a.leader_cookie=0x1000; a.mm_cookie=0x2000; return a; }
static int queue(void *v,dc_u32 qid,struct dc_queue *q)
{
    struct mock *m=v; CHECK(dc_source_valid(qid) || ((qid&0xfffff000u)==0x80946000u && m->request[2]==0x3e && m->request[3]==1)); memset(q,0,sizeof(*q));
    m->queue_calls++; if ((int)m->queue_calls==m->queue_failure_at) {
        if (m->queue_rc) return m->queue_rc;
        q->async_callbacks=m->queue_failure_waiters;
        if (m->queue_shape==1) { if (!q->async_callbacks) q->async_callbacks=1; }
        else if (m->queue_shape==2) q->broadcast=1;
        else if (m->queue_shape==3) q->sync_callback=1;
        else q->queued=1;
    }
    return 0;
}
static void reentry(struct mock *m)
{
    unsigned char raw[10]={13,32,0x60,1,10,0,1,0x80,2,0};
    extern const struct dc_ops mock_ops;
    m->reentry_rc=dc_dispatch(m->state,&m->actor,0,DC_QID,0x81cf6123,raw,10,&mock_ops,m);
    if (m->reentry_rc==DC_BUSY) m->reentry_fault=1;
}
static int allocate(void *v,dc_u32 qid,void **p,unsigned n)
{
    struct mock *m=v; m->allocs++; CHECK(dc_source_valid(qid) || ((qid&0xfffff000u)==0x80946000u && m->request[2]==0x3e && m->request[3]==1)); CHECK(n==12 || n==18);
    m->reply_qid=qid; m->reply_bytes=n;
    *p=m->allocate_null ? NULL : m->allocate_alias ? m->request : m->reply;
    if (m->reenter) reentry(m);
    if (m->corrupt_bank) m->state->layout_options.bank[m->state->layout_options.active][767]^=1;
    if (m->corrupt_tail) m->request[775]^=1;
    if (m->corrupt_metadata) m->state->layout_options.records--;
    if (m->corrupt_gate) m->state->async_gate.saved_source++;
    if (m->corrupt_fields)m->state->fields.bank[m->state->fields.active].value[0x184]^=1;
    if (m->mutate_request) { unsigned n=(unsigned)m->request[4]|((unsigned)m->request[5]<<8);m->request[n-1]^=1; }
    return m->allocate_rc;
}
static void source(void *v,void *p,dc_u32 qid)
{ struct mock *m=v; CHECK(p==m->reply && qid==DC_QID); m->source_calls++; m->reply_source=qid; }
static int send(void *v,dc_u32 qid,void *p)
{
    struct mock *m=v; CHECK(p==m->reply); CHECK(qid==m->reply_qid); CHECK(m->source_calls==1);
    m->sends++; if (!m->send_rc) memcpy(m->queued,p,m->reply_bytes); return m->send_rc;
}
static int release(void *v,dc_u32 qid,void *p)
{
    struct mock *m=v;
    if (p==m->request) { CHECK(qid==DC_QID); m->request_frees++; return m->request_free_rc; }
    CHECK(p==m->reply && qid==m->reply_qid); m->reply_frees++; return m->reply_free_rc;
}
static int interrupted(void *v)
{
    struct mock *m=v; m->interrupt_calls++;
    if (m->interrupt_reenter && m->interrupt_calls==1) reentry(m);
    return m->reentry_fault || m->interrupt_calls==m->interrupt_at;
}
const struct dc_ops mock_ops={queue,allocate,source,send,release,interrupted};
static void initialize(struct dc_state *s,struct mock *m,unsigned char *request)
{
    memset(s,0,sizeof(*s)); CHECK(!dc_initialize(s,7));
    CHECK(!dc_device_info_configure(s,7,&fixture_info)); memset(m,0,sizeof(*m));
    m->state=s; m->request=request; m->actor=actor();
}
static void p16(unsigned char *p,unsigned value)
{ p[0]=(unsigned char)value; p[1]=(unsigned char)(value>>8); }
static void p32(unsigned char *p,dc_u32 value)
{ p16(p,value&0xffff); p16(p+2,value>>16); }
/* Public numeric tuples from the source contract; other bytes are synthetic poison. */
static void layout_fixture(unsigned char *p)
{
    static const unsigned tuple[24][6]={ /* mode, enum3, rectangle1 x/y/w/h */
        {1,2,0,0,640,480},{1,1,0,38,640,404},{1,0,36,0,568,480},{0,4,107,0,426,480},
        {1,5,0,24,640,432},{1,6,0,50,640,380},{1,7,0,50,640,380},{1,3,0,0,0,0},
        {1,2,0,26,640,428},{1,1,0,60,640,360},{0,0,35,26,570,428},{0,4,106,26,428,428},
        {1,5,0,48,640,384},{1,6,0,71,640,338},{1,7,0,71,640,338},{1,3,0,0,0,0},
        {1,2,50,0,540,480},{0,1,50,38,540,404},{1,0,80,0,480,480},{0,4,140,0,360,480},
        {1,5,20,0,600,480},{0,6,50,50,540,380},{0,7,66,50,508,380},{1,3,0,0,0,0}
    };
    for (unsigned row=0;row<DC_LAYOUT_RECORDS;row++) {
        unsigned char *r=p+8+row*DC_LAYOUT_STRIDE;
        r[0]=(unsigned char)((1u<<(row/8))|0x10); r[1]=(unsigned char)tuple[row][0];
        r[2]=0xa5; r[3]=(unsigned char)tuple[row][1];
        p16(r+8,640); p16(r+10,480);
        for (unsigned field=0;field<4;field++) p16(r+12+field*2,tuple[row][field+2]);
        r[20]=(unsigned char)(240+row); r[21]=(unsigned char)(0x80+row);
        r[22]=1; r[23]=2; r[24]=(unsigned char)(row%4);
        r[25]=0x55; r[26]=0xaa; r[27]=0xff; p32(r+28,0xffffffffu-row);
    }
}
static unsigned make(unsigned slot,unsigned char *p)
{
    static const unsigned commands[DC_SLOTS]={0x118,0x119,0x11a,0x15c,0x160,0x13f,0x155,0x142,0x11b,0x15b,0x422,0x302,0x421,0x41f,0x165,0x154,0x13a,0x148,0x500,0x144,0x162,0x14c,0x172,0x143,0x41d,0x145,0x301,0x170,0x110,0x14e,0x15d,0x13e,0x14b,0x16a,0x16b,0x16c,0x15f,0x11f,0x120,0x164,0x11e,0x159,0x111,0x15e,0x161,0x404,0x409,0x401,0x402,0x400,0x408,0x405,0x406,0x40a,0x41e,0x131,0x15a,0x128,0x169,0x135};
    static const unsigned sizes[DC_SLOTS]={22,28,14,10,10,10,10,24,10,10,10,10,10,10,8,10,10,40,10,776,10,20,10,10,10,10,12,10,10,16,10,8,176,10,12,12,10,16,14,10,50,10,36,14,36,12,12,10,10,10,10,14,10,10,10,16,12,20,12,24};
    unsigned c=commands[slot],n=sizes[slot]; memset(p,0,DC_MAX_REQUEST);
    p[0]=13; p[1]=32; p[2]=(unsigned char)c; p[3]=(unsigned char)(c>>8); p16(p+4,n); p[6]=1; p[7]=0x80;
    if (slot==DC_PANEL) { p[8]=3; p[10]=1; p[20]=1; }
    if (slot==DC_LCD) { p[8]=1; p[9]=14; p[11]=14; p[12]=6; }
    if (slot==DC_LUT) p[8]=5;
    if (slot==DC_BOOT_SETTING) p[8]=2;
    if (slot==DC_NOTIFY_142) { p[11]=p[12]=1; p[16]=0x23; p[17]=0x61; p[18]=0xcf; p[19]=0x81; }
    if (slot==DC_FONT) { p[8]=3; p[9]=8; }
    if (slot==DC_TC_STEPPING_0422 || slot==DC_TC_0302) p[8]=1;
    if (slot==DC_OSD_ONOFF_0154) p[8]=7;
    if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A) p[9]=1;
    if (slot==DC_YUV_LAYOUT_0148) {
        p[8]=7; p[9]=p[10]=1; p[16]=0x80; p[17]=2; p[18]=0xe0; p[19]=1; p[32]=3;
    }
    if (slot==DC_ASYNC_GATE_0500) p[8]=1;
    if (slot==DC_LAYOUT_OPTIONS_0144) layout_fixture(p);
    if (slot==DC_OSD_014C) p[8]=2;
    if (slot==DC_COLOR_014E) { const unsigned char tuple[8]={3,0,1,0,0,0xeb,0x80,0x80};memcpy(p+8,tuple,8); }
    if (slot==DC_MODE_0145 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110) p[8]=1;
    return n;
}
static int has_reply(unsigned slot)
{ return (slot>=DC_REVERSE && slot<=DC_BOOT_SETTING) || slot==DC_DEVICE_INFO_0165 ||
         slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_YUV_LAYOUT_0148 ||
         slot==DC_ASYNC_GATE_0500 || slot==DC_LAYOUT_OPTIONS_0144 || slot==DC_OSD_0162 || slot==DC_OSD_014C || slot==DC_FINDER_HDR_0172 || slot==DC_CONTROL_0143 || slot==DC_CONTROL_041D || slot==DC_MODE_0145 || slot==DC_ADF_PATH_0301 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110 || slot==DC_COLOR_014E || slot==DC_CONTROL_015D || slot==DC_YUV_READ_013E || slot>=DC_FAILED_FIRST; }
static int tc_slot(unsigned slot) { return (slot>=DC_TC_STEPPING_0422 && slot<=DC_TC_041F) || slot==DC_CONTROL_041D || slot==DC_MODE_0145 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110; }
static int run(struct dc_state *s,struct mock *m,unsigned char *p,unsigned n)
{ transactions++; return dc_dispatch(s,&m->actor,0,DC_QID,0x81cf6123,p,(int)n,&mock_ops,m); }
static void unchanged(struct dc_state *s,const struct dc_value *before)
{ CHECK(!memcmp(s->values,before,sizeof(s->values))); CHECK(!s->commits); CHECK(!s->owner_bound); CHECK(!s->main_source); CHECK(!s->pending); }
static void success(unsigned slot,unsigned char *p,unsigned n)
{
    struct dc_state s; struct mock m; struct dc_value value,info_before; initialize(&s,&m,p);
    info_before=s.values[DC_DEVICE_INFO_0165];
    if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_YUV_LAYOUT_0148)
        memset(&s.values[slot],0xa5,sizeof(s.values[slot]));
    if (slot==DC_PANEL || tc_slot(slot) || slot==DC_OSD_ONOFF_0154) s.values[slot].scalar=0xa5a5a5a5U;
    CHECK(!run(&s,&m,p,n)); CHECK(s.commits==1 && s.owner_bound && !s.pending && !s.uncertain);
    CHECK(s.last.raw_bytes==n && !memcmp(s.last.raw,p,n));
    CHECK(s.last.committed && s.last.request_owner==DC_FREED && m.request_frees==1);
    CHECK(s.last.value_slot==slot && s.last.value_readback_rc==0);
    CHECK(s.last.value_scalar==(slot==DC_PANEL ? (dc_u32)p[9] :
          slot==DC_OSD_ONOFF_0154 ? (dc_u32)(p[8]&0xef) : tc_slot(slot) || slot==DC_PANEL_BRIGHTNESS_SLOPE_013A ? (dc_u32)p[8]:0U));
    CHECK(!dc_readback(&s,slot,&value));
    CHECK(value.known && value.revision==1 && value.bytes==(slot==DC_DEVICE_INFO_0165 ? 10U : n-8));
    CHECK(!memcmp(value.payload,slot==DC_DEVICE_INFO_0165 ? fixture_info_raw : p+8,value.bytes)); CHECK(s.generation==7);
    CHECK(value.scalar==(slot==DC_PANEL ? (dc_u32)p[9] :
          slot==DC_OSD_ONOFF_0154 ? (dc_u32)(p[8]&0xef) : tc_slot(slot) || slot==DC_PANEL_BRIGHTNESS_SLOPE_013A ? (dc_u32)p[8]:0U));
    for (unsigned i=value.bytes;i<sizeof(value.payload);i++) CHECK(!value.payload[i]);
    value.payload[0]^=0x80; value.scalar^=0xa5a5a5a5U;
    CHECK(s.values[slot].scalar==(slot==DC_PANEL ? (dc_u32)p[9] :
          slot==DC_OSD_ONOFF_0154 ? (dc_u32)(p[8]&0xef) : tc_slot(slot) || slot==DC_PANEL_BRIGHTNESS_SLOPE_013A ? (dc_u32)p[8]:0U));
    CHECK(!memcmp(s.values[slot].payload,slot==DC_DEVICE_INFO_0165 ? fixture_info_raw : p+8,s.values[slot].bytes));
    CHECK(!memcmp(&info_before,&s.values[DC_DEVICE_INFO_0165],sizeof(info_before)));
    if (tc_slot(slot) || slot==DC_DEVICE_INFO_0165 || slot==DC_OSD_ONOFF_0154 ||
        slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_YUV_LAYOUT_0148) CHECK(!s.main_source);
    CHECK(m.allocs==(unsigned)has_reply(slot)); CHECK(m.sends==(unsigned)has_reply(slot)); CHECK(!m.reply_frees);
    CHECK(s.request_frees==1 && s.replies==(unsigned)has_reply(slot));
    if (has_reply(slot)) {
        unsigned bytes=slot==DC_DEVICE_INFO_0165 ? 18 : 12;
        unsigned char expected[18]={13,32,0,0,0,0,1,0x80};
        expected[2]=p[2]; expected[3]=(unsigned char)(p[3]|0x10); expected[4]=(unsigned char)bytes;
        if (slot==DC_DEVICE_INFO_0165) memcpy(expected+8,fixture_info_raw,10);
        CHECK(m.reply_bytes==bytes && s.last.reply_bytes==bytes);
        CHECK(!memcmp(m.queued,expected,bytes)); CHECK(s.last.reply_owner==DC_RECEIVER && s.last.published);
        CHECK(m.reply_qid==0x81cf6123 && m.reply_source==DC_QID);
    } else { CHECK(!s.last.reply_bytes && !s.last.published && s.last.reply_owner==DC_NONE); CHECK(!m.queue_calls); }
}
static void negative(unsigned slot,unsigned char *p,unsigned n)
{
    struct dc_state s; struct mock m; struct dc_value before[DC_SLOTS]; (void)slot;
    initialize(&s,&m,p); memcpy(before,s.values,sizeof(before));
    CHECK(run(&s,&m,p,n)==DC_BAD); unchanged(&s,before); CHECK(!m.allocs && !m.request_frees && !m.sends);
    CHECK(s.last.request_owner==DC_CALLER && !s.uncertain);
    CHECK(s.last.value_readback_rc==DC_NOT_CALLED);
}
static void command_cases(void)
{
    unsigned slot,i; unsigned char p[DC_MAX_REQUEST+1];
    for (slot=0;slot<DC_ASYNC_GATE_0500;slot++) {
        unsigned n=make(slot,p); success(slot,p,n);
        for (i=0;i<8;i++) { unsigned char old=p[i]; p[i]^=0x40; negative(slot,p,n); p[i]=old; }
        negative(slot,p,n-1); negative(slot,p,n+1);
        make(slot,p); p[8]=255;
        if (slot==DC_TC_0421 || slot==DC_TC_041F || slot==DC_DEVICE_INFO_0165 || slot==DC_PANEL_BRIGHTNESS_SLOPE_013A) success(slot,p,n); else negative(slot,p,n);
        if (slot==DC_REVERSE) { make(slot,p); p[8]=p[9]=p[10]=1; negative(slot,p,n); }
        if (slot==DC_LCD) { make(slot,p); p[8]=2; negative(slot,p,n); make(slot,p); p[12]=1; negative(slot,p,n); }
        if (slot==DC_NOTIFY_142) { make(slot,p); p[18]=0; negative(slot,p,n); }
        if (slot==DC_OSD_ONOFF_0154) { make(slot,p); p[9]=1; negative(slot,p,n); }
        if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_YUV_LAYOUT_0148) {
            make(slot,p);
            for (i=0;i<n;i++) for (unsigned bit=0;bit<8;bit++) {
                if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A && (i==8 || (i==9 && bit==0))) continue;
                p[i]^=(unsigned char)(1u<<bit); negative(slot,p,n); p[i]^=(unsigned char)(1u<<bit);
            }
            for (i=0;i<=DC_MAX_REQUEST+1;i++) if (i!=n) negative(slot,p,i);
        }
    }
    for (i=0;i<6;i++) { static const unsigned char r[6][3]={{0,0,0},{0,1,1},{1,1,0},{0,1,0},{1,0,1},{0,0,1}};
        unsigned n=make(DC_REVERSE,p); memcpy(p+8,r[i],3); success(DC_REVERSE,p,n); }
    for (i=0;i<=255;i++) {
        unsigned n=make(DC_LUT,p); p[8]=(unsigned char)i; if (i<=5) success(DC_LUT,p,n); else negative(DC_LUT,p,n);
        n=make(DC_LCD,p); p[12]=(unsigned char)i;
        if (i==2 || i==4 || i==6 || i==8 || i==10 || i==14) success(DC_LCD,p,n); else negative(DC_LCD,p,n);
        n=make(DC_TC_STEPPING_0422,p); p[8]=(unsigned char)i;
        if (i==1) success(DC_TC_STEPPING_0422,p,n); else negative(DC_TC_STEPPING_0422,p,n);
        n=make(DC_TC_0302,p); p[8]=(unsigned char)i;
        if (i==1) success(DC_TC_0302,p,n); else negative(DC_TC_0302,p,n);
        n=make(DC_TC_0421,p); p[8]=(unsigned char)i; success(DC_TC_0421,p,n);
        n=make(DC_TC_041F,p); p[8]=(unsigned char)i; success(DC_TC_041F,p,n);
        n=make(DC_FONT,p); p[9]=(unsigned char)i; if (i>=1 && i<=16) success(DC_FONT,p,n); else negative(DC_FONT,p,n);
        n=make(DC_PANEL,p); p[9]=(unsigned char)i; if (i<=1) success(DC_PANEL,p,n); else negative(DC_PANEL,p,n);
        n=make(DC_PANEL,p); p[20]=(unsigned char)i; if (i<=2) success(DC_PANEL,p,n); else negative(DC_PANEL,p,n);
        n=make(DC_CONTROL_041D,p); p[8]=(unsigned char)i; success(DC_CONTROL_041D,p,n);
        p[9]=1; negative(DC_CONTROL_041D,p,n);
        n=make(DC_OSD_ONOFF_0154,p); p[8]=(unsigned char)i;
        if (i==7) success(DC_OSD_ONOFF_0154,p,n); else negative(DC_OSD_ONOFF_0154,p,n);
    }
    for (slot=DC_OSD_13F;slot<=DC_OSD_15B;slot++) if (slot!=DC_NOTIFY_142 && slot!=DC_FONT) {
        unsigned n=make(slot,p); p[8]=1; success(slot,p,n); p[9]=1; negative(slot,p,n);
    }
    for (i=0;i<48;i++) { unsigned n=make(DC_PANEL,p); p[10]=(unsigned char)(i&1); p[17]=(unsigned char)((i>>1)%3);
        p[19]=(unsigned char)((i/6)&1); p[20]=(unsigned char)((i/12)&1); p[21]=(unsigned char)((i/24)&1); success(DC_PANEL,p,n); }
}
static void failure_cases(void)
{
    unsigned slot,mode; unsigned char p[DC_MAX_REQUEST];
    for (slot=0;slot<DC_ASYNC_GATE_0500;slot++) {
        for (mode=0;mode<14;mode++) {
            struct dc_state s; struct mock m; struct dc_value before[DC_SLOTS]; unsigned n=make(slot,p);
            initialize(&s,&m,p); memcpy(before,s.values,sizeof(before));
            if (!has_reply(slot) && mode!=0 && mode!=8 && mode!=9 && mode!=13) continue;
            switch (mode) {
            case 0: m.interrupt_at=1; break;
            case 1: m.queue_failure_at=1; m.queue_rc=-77; break;
            case 2: m.allocate_rc=-78; m.allocate_null=1; break;
            case 3: m.allocate_null=1; break;
            case 4: m.allocate_rc=-79; break;
            case 5: m.queue_failure_at=2; break;
            case 6: m.send_rc=-80; break;
            case 7: m.send_rc=-81; m.reply_free_rc=-82; break;
            case 8: m.request_free_rc=-83; break;
            case 9: m.interrupt_at=has_reply(slot) ? 3 : 2; break;
            case 10: m.reenter=1; break;
            case 11: m.allocate_alias=1; break;
            case 12: m.interrupt_at=2; break;
            case 13: m.interrupt_reenter=1; break;
            }
            CHECK(run(&s,&m,p,n)!=0);
            if (has_reply(slot) && (mode==8 || mode==9)) {
                CHECK(s.commits==1 && s.last.published && s.last.committed && s.uncertain);
                CHECK(m.sends==1 && !m.reply_frees);
                CHECK(slot==DC_DEVICE_INFO_0165 ? !memcmp(s.values,before,sizeof(before)) :
                      !memcmp(s.values[slot].payload,p+8,n-8));
                CHECK(s.last.request_owner==(mode==8 ? DC_UNRESOLVED : DC_FREED));
            } else {
                unchanged(&s,before); CHECK(s.last.rollback); CHECK(!s.last.published);
                CHECK(s.last.request_owner==(!has_reply(slot) && mode==8 ? DC_UNRESOLVED :
                                             !has_reply(slot) && mode==9 ? DC_FREED : DC_CALLER));
                if (mode==4 || mode==5 || mode==6 || mode==7 || mode==10 || mode==12) CHECK(m.reply_frees==1);
                if (mode==7 || mode==8 || mode==11) CHECK(s.uncertain);
                if (mode==11) CHECK(!m.reply_frees && !m.request_frees && s.last.reply_owner==DC_UNRESOLVED);
            }
            CHECK(m.request_frees==(unsigned)(mode==8 || mode==9));
            CHECK(s.request_frees==(unsigned)(mode==9));
            if (has_reply(slot) && mode>=4 && mode!=11 && mode!=13) CHECK(s.last.reply_bytes==(slot==DC_DEVICE_INFO_0165 ? 18U : 12U));
            if (!has_reply(slot)) CHECK(!m.allocs && !m.sends && !m.reply_frees && !s.last.reply_bytes);
            if (slot==DC_DEVICE_INFO_0165) CHECK(!memcmp(s.values,before,sizeof(before)));
            if (mode==10 || mode==13) CHECK(m.reentry_rc==DC_BUSY);
        }
    }
}
static void configure_rejected(struct dc_state *s,dc_u64 generation,const struct dc_device_info *info)
{
    struct dc_state before=*s;
    CHECK(dc_device_info_configure(s,generation,info)==DC_BAD);
    CHECK(!memcmp(s,&before,sizeof(before)));
}
static void device_info_configuration(void)
{
    static const struct dc_device_info valid[]={
        {640,480,1,0,0,0}, {0,0,0,0,0,0}, {1920,1080,2,720,480,3},
        {65535,43690,3,65532,49149,1}, {0,0,0,65520,36855,2}
    };
    struct dc_state clean={0},s; struct dc_value value; unsigned char p[DC_MAX_REQUEST];
    unsigned n=make(DC_DEVICE_INFO_0165,p);
    CHECK(!strcmp(DC_INFO_PROFILE,"virtual-vdf-info-v1"));
    CHECK(dc_device_info_configure(NULL,7,&fixture_info)==DC_BAD);
    configure_rejected(&clean,7,&fixture_info);
    CHECK(!dc_initialize(&clean,7));
    CHECK(dc_readback(&clean,DC_DEVICE_INFO_0165,&value)==DC_BUSY);
    configure_rejected(&clean,7,NULL); configure_rejected(&clean,0,&fixture_info);
    configure_rejected(&clean,8,&fixture_info);
    for (unsigned mode=0;mode<7;mode++) {
        s=clean;
        switch (mode) {
        case 0:s.owner_bound=1;break; case 1:s.pending=1;break; case 2:s.uncertain=1;break;
        case 3:s.requests=1;break; case 4:s.commits=1;break; case 5:s.main_source=0x81cf6123;break;
        case 6:s.generation=8;break;
        }
        configure_rejected(&s,7,&fixture_info);
    }
    for (unsigned device=0;device<2;device++) for (unsigned mode=0;mode<10;mode++) {
        struct dc_device_info input=fixture_info;
        unsigned width=640,height=480,aspect=1;
        switch (mode) {
        case 0:width=65536;break; case 1:height=65536;break; case 2:aspect=4;break;
        case 3:width=0;break; case 4:height=0;break; case 5:width=641;break;
        case 6:aspect=0;break; case 7:width=height=0;break;
        case 8:aspect=2;break; case 9:aspect=3;break;
        }
        if (device) { input.evf_width=width; input.evf_height=height; input.evf_aspect=aspect; }
        else { input.panel_width=width; input.panel_height=height; input.panel_aspect=aspect; }
        s=clean; configure_rejected(&s,7,&input);
    }
    for (unsigned i=0;i<sizeof(valid)/sizeof(valid[0]);i++) {
        struct mock m; struct dc_device_info input=valid[i]; struct dc_value source_before;
        struct dc_state configured;
        unsigned fields[4]={input.panel_width,input.panel_height,input.evf_width,input.evf_height};
        unsigned char expected[18]={13,32,0x65,0x11,18,0,1,0x80};
        for (unsigned j=0;j<4;j++) { expected[8+j*2]=(unsigned char)fields[j]; expected[9+j*2]=(unsigned char)(fields[j]>>8); }
        expected[16]=(unsigned char)input.panel_aspect; expected[17]=(unsigned char)input.evf_aspect;
        initialize(&s,&m,p); s=clean;
        CHECK(!dc_device_info_configure(&s,7,&input)); configured=s;
        CHECK(!s.requests && !s.commits && !s.replies && !s.owner_bound);
        CHECK(!dc_device_info_configure(&s,7,&input) && !memcmp(&s,&configured,sizeof(s)));
        CHECK(!dc_readback(&s,DC_DEVICE_INFO_0165,&source_before));
        CHECK(source_before.known==1 && source_before.bytes==10 && source_before.revision==1 && !source_before.scalar);
        CHECK(!memcmp(source_before.payload,expected+8,10));
        input=valid[i ? 0 : 1]; configure_rejected(&s,7,&input);
        CHECK(!memcmp(&source_before,&s.values[DC_DEVICE_INFO_0165],sizeof(source_before)));
        CHECK(!dc_readback(&s,DC_DEVICE_INFO_0165,&value)); value.payload[0]^=1;
        CHECK(!memcmp(&source_before,&s.values[DC_DEVICE_INFO_0165],sizeof(source_before)));
        CHECK(!run(&s,&m,p,n)); CHECK(m.reply_bytes==18 && !memcmp(m.queued,expected,18));
        CHECK(!memcmp(&source_before,&s.values[DC_DEVICE_INFO_0165],sizeof(source_before)));
        CHECK(s.commits==1 && s.owner_bound && !s.main_source && m.request_frees==1);
        configure_rejected(&s,7,&valid[i]);
    }
}
static void device_info_query_guards(void)
{
    unsigned char p[DC_MAX_REQUEST]; unsigned n=make(DC_DEVICE_INFO_0165,p);
    for (unsigned mode=0;mode<12;mode++) {
        struct dc_state s; struct mock m; struct dc_value before[DC_SLOTS];
        initialize(&s,&m,p);
        struct dc_value *v=&s.values[DC_DEVICE_INFO_0165];
        switch (mode) {
        case 0:memset(v,0,sizeof(*v));break; case 1:v->bytes=9;break; case 2:v->revision=0;break;
        case 3:v->payload[0]^=1;break; case 4:v->payload[8]=4;break; case 5:v->payload[9]=1;break;
        case 6:v->payload[19]=1;break; case 7:v->scalar=1;break; case 8:v->known=2;break;
        case 9:v->bytes=sizeof(v->payload);break; case 10:v->revision=2;break;
        case 11:v->payload[sizeof(v->payload)-1]=1;break;
        }
        memcpy(before,s.values,sizeof(before));
        CHECK(run(&s,&m,p,n)==DC_BUSY); unchanged(&s,before);
        CHECK(s.last.value_slot==DC_DEVICE_INFO_0165 && s.last.value_readback_rc==DC_BUSY);
        CHECK(s.last.request_owner==DC_CALLER && !s.last.published && !s.last.reply_bytes);
        CHECK(!m.allocs && !m.sends && !m.request_frees && !m.reply_frees);
    }
    for (unsigned mode=0;mode<3;mode++) {
        struct dc_state s; struct mock m; struct dc_value before[DC_SLOTS];
        initialize(&s,&m,p); memcpy(before,s.values,sizeof(before));
        if (mode==2) m.actor.is_im=0;
        CHECK(dc_dispatch(&s,&m.actor,mode==0,DC_QID,mode==1 ? 0x81cf7123 : 0x81cf6123,p,n,&mock_ops,&m)==DC_BAD);
        unchanged(&s,before); CHECK(!m.allocs && !m.request_frees && !m.sends);
    }
    {
        unsigned char exact[8]; struct dc_state s; struct mock m; struct dc_value before;
        memcpy(exact,p,sizeof(exact)); initialize(&s,&m,exact); before=s.values[DC_DEVICE_INFO_0165];
        CHECK(!run(&s,&m,exact,sizeof(exact)));
        m.source_calls=0; s.main_source=0x81cf6001;
        CHECK(!dc_dispatch(&s,&m.actor,0,DC_QID,0x81cf614b,exact,sizeof(exact),&mock_ops,&m));
        CHECK(s.main_source==0x81cf6001 && s.commits==2 && s.replies==2 && m.request_frees==2);
        CHECK(m.reply_bytes==18 && m.reply_qid==0x81cf614b && m.reply_source==DC_QID);
        struct dc_actor other=m.actor; other.mm_cookie++;
        CHECK(dc_dispatch(&s,&other,0,DC_QID,0x81cf614b,exact,sizeof(exact),&mock_ops,&m)==DC_BAD);
        CHECK(s.commits==2 && s.replies==2 && m.request_frees==2 && !s.uncertain);
        CHECK(!memcmp(&before,&s.values[DC_DEVICE_INFO_0165],sizeof(before)));
    }
}
static void ownership_and_actor(void)
{
    unsigned char p[DC_MAX_REQUEST]; unsigned n=make(DC_LUT,p); struct dc_state s; struct mock m;
    struct dc_actor other; struct dc_value v;
    initialize(&s,&m,p); CHECK(dc_readback(&s,DC_LUT,&v)==DC_BUSY);
    CHECK(!dc_parameters_valid(0,DC_PROFILE) && !dc_parameters_valid(1,NULL));
    CHECK(dc_parameters_valid(1,DC_PROFILE) && !dc_parameters_valid(1,"display-control-ui-v2"));
    CHECK(dc_initialize(&s,8)==DC_BAD); CHECK(dc_initialize(NULL,1)==DC_BAD);
    CHECK(dc_readback(&s,DC_SLOTS,&v)==DC_BAD); CHECK(dc_readback(&s,0,NULL)==DC_BAD);
    CHECK(dc_dispatch(&s,&m.actor,1,DC_QID,0x81cf6123,p,n,&mock_ops,&m)==DC_BAD);
    CHECK(!run(&s,&m,p,n));
    CHECK(dc_actor_equal(&s.owner,&m.actor));
    for (unsigned i=0;i<8;i++) {
        other=m.actor;
        switch (i) { case 0: other.tgid++; break; case 1: other.is_im=0; break; case 2: other.start_time++; break;
        case 3: other.start_boottime++; break; case 4: other.exec_id++; break; case 5: other.leader_cookie++; break;
        case 6: other.mm_cookie++; break; default: other.mm_cookie=0; }
        CHECK(dc_dispatch(&s,&other,0,DC_QID,0x81cf6123,p,n,&mock_ops,&m)==DC_BAD);
        CHECK(s.commits==1 && !s.uncertain);
    }
    CHECK(dc_dispatch(&s,&m.actor,0,0x9004015e,0,p,n,&mock_ops,&m)==DC_BAD);
    CHECK(s.outside==1 && s.commits==1 && !s.uncertain);
    CHECK(dc_dispatch(&s,&m.actor,0,DC_QID,0x81cf7123,p,n,&mock_ops,&m)==DC_BAD);
    CHECK(dc_dispatch(&s,&m.actor,0,DC_QID,0x81cf6123,NULL,n,&mock_ops,&m)==DC_BAD);
    s.requests=~(dc_u64)0; CHECK(run(&s,&m,p,n)==DC_UNCERTAIN); CHECK(s.commits==1);
    initialize(&s,&m,p); s.commits=~(dc_u64)0; CHECK(run(&s,&m,p,n)==DC_UNCERTAIN);
    initialize(&s,&m,p); s.generation=0; CHECK(run(&s,&m,p,n)==DC_BAD);
    initialize(&s,&m,p); s.uncertain=1; CHECK(run(&s,&m,p,n)==DC_UNCERTAIN);
    initialize(&s,&m,p); pid_t pid=fork(); CHECK(pid>=0);
    if (!pid) { struct dc_actor child=actor(); _exit(dc_actor_equal(&child,&m.actor) ? 1 : 0); }
    int status; CHECK(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
}
static void successive_values_and_main(void)
{
    unsigned char p[DC_MAX_REQUEST]; unsigned n=make(DC_OSD_13F,p); struct dc_state s; struct mock m;
    initialize(&s,&m,p); CHECK(!run(&s,&m,p,n)); CHECK(s.main_source==0x81cf6123);
    p[8]=1; CHECK(!run(&s,&m,p,n)); CHECK(s.values[DC_OSD_13F].payload[0]==1 && s.commits==2);
    n=make(DC_NOTIFY_142,p); CHECK(!run(&s,&m,p,n)); CHECK(s.commits==3);
    p[16]++; CHECK(run(&s,&m,p,n)==DC_BAD && s.commits==3);
    n=make(DC_OSD_13F,p);
    CHECK(dc_dispatch(&s,&m.actor,0,DC_QID,0x81cf6124,p,n,&mock_ops,&m)==DC_BAD && s.commits==3);
    n=make(DC_LUT,p); m.send_rc=-99; struct dc_value old=s.values[DC_LUT];
    CHECK(run(&s,&m,p,n)==-99 && s.commits==3); CHECK(!memcmp(&old,&s.values[DC_LUT],sizeof(old)));
    m.send_rc=0; m.source_calls=0; CHECK(!run(&s,&m,p,n)); CHECK(s.commits==4);
}
static void osd_dynamic_source(void)
{
    const unsigned char expected[10]={13,32,0x54,1,10,0,1,0x80,7,0};
    unsigned char p[DC_MAX_REQUEST]; unsigned n=make(DC_OSD_ONOFF_0154,p);
    struct dc_state s; struct mock m; struct dc_value value,info_before;
    CHECK(DC_SLOTS==60 && DC_FAILED_FIRST==32 && DC_FAILED_COUNT==28 && DC_DEVICE_INFO_0165==14 && DC_OSD_ONOFF_0154==15 && DC_OSD_0162==20 && DC_CONTROL_041D==24 && DC_MODE_0145==25 && DC_ADF_PATH_0301==26 && DC_CONTROL_0170==27 && DC_CONTROL_0110==28 && DC_COLOR_014E==29 && DC_CONTROL_015D==30 && DC_YUV_READ_013E==31);
    CHECK(DC_OSD_014C==21 && DC_FINDER_HDR_0172==22 && DC_CONTROL_0143==23);
    for (unsigned value=0;value<256;value++) {
        unsigned char control[DC_MAX_REQUEST]; unsigned n=make(DC_CONTROL_0143,control);
        control[8]=(unsigned char)value;
        if (value<2) success(DC_CONTROL_0143,control,n); else negative(DC_CONTROL_0143,control,n);
    }
    for (unsigned value=0;value<256;value++) for (unsigned device=0;device<3;device++) {
        unsigned char slope[DC_MAX_REQUEST]; unsigned n=make(DC_PANEL_BRIGHTNESS_SLOPE_013A,slope);
        slope[8]=(unsigned char)value; slope[9]=(unsigned char)device;
        success(DC_PANEL_BRIGHTNESS_SLOPE_013A,slope,n);
    }
    for (unsigned mode=0;mode<3;mode++) {
        unsigned char hdr[DC_MAX_REQUEST]; unsigned n=make(DC_FINDER_HDR_0172,hdr);
        p16(hdr+8,mode==2 ? 0x101 : mode); success(DC_FINDER_HDR_0172,hdr,n);
    }
    for (unsigned bad=0;bad<4;bad++) {
        static const unsigned rejected[]={2,0x100,0x102,0xffff};
        unsigned char hdr[DC_MAX_REQUEST]; unsigned n=make(DC_FINDER_HDR_0172,hdr);
        p16(hdr+8,rejected[bad]); negative(DC_FINDER_HDR_0172,hdr,n);
    }
    for (unsigned mode=0;mode<4;mode++) {
        unsigned char control[DC_MAX_REQUEST]; unsigned n=make(DC_OSD_0162,control);
        control[8]=mode&1; control[9]=mode>>1; success(DC_OSD_0162,control,n);
    }
    {
        unsigned char control[DC_MAX_REQUEST]; unsigned n=make(DC_OSD_014C,control);
        success(DC_OSD_014C,control,n);
    }
    CHECK(DC_PANEL_BRIGHTNESS_SLOPE_013A==16 && DC_YUV_LAYOUT_0148==17 && DC_MAX_REQUEST==776);
    CHECK(DC_ASYNC_GATE_0500==18 && DC_LAYOUT_OPTIONS_0144==19 && DC_RECORD_BYTES==40);
    CHECK(sizeof(((struct dc_record *)0)->raw)==40);
    CHECK(sizeof(value.payload)==32);
    CHECK(n==sizeof(expected) && !memcmp(p,expected,n));
    initialize(&s,&m,p); info_before=s.values[DC_DEVICE_INFO_0165];
    CHECK(dc_readback(&s,DC_OSD_ONOFF_0154,&value)==DC_BUSY);
    s.main_source=0x81cf6001; s.values[DC_OSD_ONOFF_0154].scalar=0xa5a5a5a5U;
    CHECK(!dc_dispatch(&s,&m.actor,0,DC_QID,0x81cf614b,p,n,&mock_ops,&m));
    CHECK(s.last.source==0x81cf614b && s.last.raw_bytes==10 && !memcmp(s.last.raw,expected,10));
    CHECK(!dc_readback(&s,DC_OSD_ONOFF_0154,&value));
    CHECK(value.known==1 && value.bytes==2 && value.revision==1 && value.scalar==7);
    CHECK(value.payload[0]==7 && value.payload[1]==0);
    CHECK(s.last.value_readback_rc==0 && s.last.value_scalar==7 && s.last.committed);
    CHECK(s.main_source==0x81cf6001 && s.owner_bound && s.commits==1 && !s.uncertain);
    CHECK(m.request_frees==1 && s.request_frees==1 && s.last.request_owner==DC_FREED && !s.last.request_free_rc);
    CHECK(!m.allocs && !m.sends && !m.source_calls && !m.queue_calls && !m.reply_frees && !s.replies);
    CHECK(s.last.allocate_rc==DC_NOT_CALLED && s.last.send_rc==DC_NOT_CALLED && !s.last.reply_bytes && !s.last.published);
    CHECK(!memcmp(&info_before,&s.values[DC_DEVICE_INFO_0165],sizeof(info_before)));
}
static void finite_configuration_guards(void)
{
    static const unsigned char slope[10]={13,32,0x3a,1,10,0,1,0x80,0,1};
    static const unsigned char layout[40]={
        13,32,0x48,1,40,0,1,0x80, 7,1,1,0, 0,0,0,0, 0x80,2,0xe0,1,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 3,0,0,0, 0,0,0,0
    };
    unsigned char p[DC_MAX_REQUEST];
    for (unsigned slot=DC_PANEL_BRIGHTNESS_SLOPE_013A;slot<=DC_YUV_LAYOUT_0148;slot++) {
        unsigned n=make(slot,p);
        CHECK(n==(slot==DC_YUV_LAYOUT_0148 ? sizeof(layout) : sizeof(slope)));
        CHECK(!memcmp(p,slot==DC_YUV_LAYOUT_0148 ? layout : slope,n));
        for (unsigned mode=0;mode<11;mode++) {
            struct dc_state s; struct mock m; struct dc_value before[DC_SLOTS];
            initialize(&s,&m,p);
            struct dc_value *info=&s.values[DC_DEVICE_INFO_0165];
            switch (mode) {
            case 0:memset(info,0,sizeof(*info));break;
            case 1:info->known=2;break; case 2:info->bytes=32;break;
            case 3:info->revision=2;break; case 4:info->scalar=1;break;
            case 5:info->payload[0]^=1;break; case 6:info->payload[9]=1;break;
            case 7:info->payload[31]=1;break;
            case 8: {
                const struct dc_device_info none={0,0,0,0,0,0};
                memset(&s,0,sizeof(s)); CHECK(!dc_initialize(&s,7));
                CHECK(!dc_device_info_configure(&s,7,&none)); break;
            }
            case 9: {
                const struct dc_device_info mismatch={800,600,1,0,0,0};
                memset(&s,0,sizeof(s)); CHECK(!dc_initialize(&s,7));
                CHECK(!dc_device_info_configure(&s,7,&mismatch)); break;
            }
            case 10: {
                const struct dc_device_info evf={640,480,1,640,480,1};
                memset(&s,0,sizeof(s)); CHECK(!dc_initialize(&s,7));
                CHECK(!dc_device_info_configure(&s,7,&evf)); break;
            }
            }
            memset(&s.values[slot],0xa5,sizeof(s.values[slot])); memcpy(before,s.values,sizeof(before));
            if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A && mode>=9) {
                CHECK(!run(&s,&m,p,n));
                CHECK(!memcmp(&s.values[DC_DEVICE_INFO_0165],&before[DC_DEVICE_INFO_0165],sizeof(*info)));
                CHECK(!s.values[slot].scalar && m.request_frees==1 && m.sends==1);
                continue;
            }
            CHECK(run(&s,&m,p,n)==DC_BUSY); unchanged(&s,before);
            CHECK(s.last.value_slot==slot && s.last.value_readback_rc==DC_BUSY);
            CHECK(s.last.request_owner==DC_CALLER && !s.last.published && !s.last.reply_bytes);
            CHECK(!m.allocs && !m.sends && !m.request_frees && !m.reply_frees);
        }
        {
            struct dc_state s; struct mock m; struct dc_value info,before[DC_SLOTS],value;
            initialize(&s,&m,p); info=s.values[DC_DEVICE_INFO_0165];
            s.main_source=0x81cf6001;
            CHECK(!dc_dispatch(&s,&m.actor,0,DC_QID,0x81cf614b,p,n,&mock_ops,&m));
            CHECK(s.main_source==0x81cf6001 && m.reply_qid==0x81cf614b && m.reply_source==DC_QID);
            CHECK(m.reply_bytes==12 && s.last.value_readback_rc==0 && !s.last.value_scalar);
            CHECK(m.request_frees==1 && m.sends==1 && s.commits==1 && s.replies==1);
            memcpy(before,s.values,sizeof(before));
            CHECK(!dc_readback(&s,slot,&value)); value.payload[0]^=0xff;
            CHECK(!memcmp(s.values,before,sizeof(before)));
            struct dc_actor other=m.actor; other.exec_id++;
            CHECK(dc_dispatch(&s,&other,0,DC_QID,0x81cf614c,p,n,&mock_ops,&m)==DC_BAD);
            CHECK(!memcmp(s.values,before,sizeof(before)) && s.commits==1 && m.request_frees==1);
            m.source_calls=0;
            CHECK(!dc_dispatch(&s,&m.actor,0,DC_QID,0x81cf614c,p,n,&mock_ops,&m));
            CHECK(m.reply_qid==0x81cf614c && s.main_source==0x81cf6001 && s.commits==2);
            CHECK(m.request_frees==2 && s.replies==2 && !s.uncertain);
            CHECK(!memcmp(&info,&s.values[DC_DEVICE_INFO_0165],sizeof(info)));
            CHECK(dc_initialize(&s,8)==DC_BAD);
            memset(&s,0,sizeof(s)); CHECK(!dc_initialize(&s,8));
            configure_rejected(&s,7,&fixture_info); memcpy(before,s.values,sizeof(before));
            CHECK(run(&s,&m,p,n)==DC_BUSY); unchanged(&s,before);
            CHECK(m.request_frees==2 && s.generation==8 && !s.replies);
        }
    }
}
static void prior_value_rollback(void)
{
    unsigned char p[DC_MAX_REQUEST];
    for (unsigned slot=0;slot<DC_ASYNC_GATE_0500;slot++) {
        struct dc_state s; struct mock m; unsigned n=make(slot,p); struct dc_value before[DC_SLOTS];
        initialize(&s,&m,p); CHECK(!run(&s,&m,p,n)); memcpy(before,s.values,sizeof(before));
        struct dc_actor other=m.actor; other.mm_cookie++;
        CHECK(dc_dispatch(&s,&other,0,DC_QID,0x81cf6123,p,n,&mock_ops,&m)==DC_BAD);
        CHECK(!memcmp(s.values,before,sizeof(before)) && s.commits==1 && !s.uncertain && m.request_frees==1);
        CHECK(m.allocs==(unsigned)has_reply(slot) && m.sends==(unsigned)has_reply(slot));
        m.interrupt_calls=0; m.interrupt_at=1;
        CHECK(run(&s,&m,p,n)==DC_BUSY); CHECK(!memcmp(s.values,before,sizeof(before)));
        CHECK(s.commits==1 && s.owner_bound && !s.uncertain && s.last.request_owner==DC_CALLER);
        m.interrupt_at=0; m.interrupt_calls=0; m.source_calls=0;
        CHECK(!run(&s,&m,p,n)); CHECK(s.commits==2 && s.values[slot].revision==(slot==DC_DEVICE_INFO_0165 ? 1U : 2U));
        if (slot==DC_DEVICE_INFO_0165) CHECK(!memcmp(s.values,before,sizeof(before)));
    }
}
static void new_initialize(struct dc_state *s,struct mock *m,unsigned char *p,unsigned slot)
{
    initialize(s,m,p);
    if (slot==DC_ASYNC_GATE_0500) s->main_source=0x81cf6123;
    memset(s->layout_options.bank[0],0x55,DC_LAYOUT_BYTES);
    memset(s->layout_options.bank[1],0xaa,DC_LAYOUT_BYTES);
}
static void check_layout(const struct dc_state *s,const unsigned char *request)
{
    const struct dc_layout_options *p=&s->layout_options;
    const struct dc_value *summary=&s->values[DC_LAYOUT_OPTIONS_0144];
    CHECK(p->known==1 && p->active<2 && p->bytes==768 && p->records==24 && p->dirty_pending==1);
    CHECK(p->generation==s->generation && p->revision==s->commits && p->last_input_bytes==776 && p->converted_bytes==768);
    CHECK(summary->known==1 && summary->bytes==8 && summary->revision==p->revision && !summary->scalar);
    CHECK(summary->payload[0]==0 && summary->payload[1]==3 && summary->payload[2]==24 && !summary->payload[3]);
    CHECK(summary->payload[4]==p->active && summary->payload[5]==1 && !summary->payload[6] && !summary->payload[7]);
    for (unsigned row=0;row<24;row++) for (unsigned offset=0;offset<32;offset++) {
        unsigned char input=request[8+row*32+offset],actual=p->bank[p->active][row*32+offset];
        unsigned char expected=offset==0 ? input&0xef :
            offset==2 || offset==22 || offset==23 || (offset>=25 && offset<=27) ? 0 : input;
        CHECK(actual==expected);
    }
    CHECK(s->last.raw_bytes==40 && s->last.bytes==776 && !memcmp(s->last.raw,request,40));
}
static void check_new_success(struct dc_state *s,struct mock *m,unsigned slot,const unsigned char *p)
{
    unsigned char expected[12]={13,32,0,0,12,0,1,0x80};
    expected[2]=p[2]; expected[3]=p[3]|0x10;
    if(slot==DC_YUV_READ_013E || (slot>=DC_FAILED_FIRST && !dc_fields_owned((unsigned)p[2]|((unsigned)p[3]<<8))))memset(expected+8,0xff,4);
    CHECK(s->last.committed && s->last.published && s->last.request_owner==DC_FREED && !s->uncertain);
    CHECK(s->last.reply_owner==DC_RECEIVER && s->last.reply_bytes==12 && !s->last.value_readback_rc);
    CHECK(m->reply_source==DC_QID && m->reply_qid==0x81cf6123 && m->reply_bytes==12);
    CHECK(!memcmp(m->queued,expected,12));
    CHECK(m->allocs==s->commits && m->sends==s->commits && m->request_frees==s->commits && !m->reply_frees);
    if (slot==DC_LAYOUT_OPTIONS_0144) check_layout(s,p);
    else if (slot!=DC_ASYNC_GATE_0500) {
        unsigned command=(unsigned)p[2]|((unsigned)p[3]<<8);
        unsigned owned=slot>=DC_FAILED_FIRST && dc_fields_owned(command);
        unsigned bytes=slot>=DC_FAILED_FIRST && !owned ? 0:((unsigned)p[4]|((unsigned)p[5]<<8))-8;
        CHECK(s->last.value_scalar==(slot==DC_YUV_READ_013E || (slot>=DC_FAILED_FIRST && !owned) ? ~0u : owned ? 0u : (slot==DC_CONTROL_041D || slot==DC_MODE_0145 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110) ? (dc_u32)p[8]:0U) && s->values[slot].bytes==bytes);
        CHECK(!memcmp(s->values[slot].payload,p+8,bytes));
    } else {
        const struct dc_async_gate *g=&s->async_gate;
        CHECK(g->known==1 && g->gate==1 && g->saved_source==0x81cf6123);
        CHECK(g->generation==7 && g->revision==s->commits && s->last.value_scalar==1);
        CHECK(s->values[slot].scalar==1 && s->values[slot].bytes==2 && s->values[slot].payload[0]==1);
        CHECK(s->main_source==0x81cf6123 && s->last.raw_bytes==10 && !memcmp(s->last.raw,p,10));
    }
}
static void new_success(unsigned slot,unsigned char *p)
{
    struct dc_state s; struct mock m; struct dc_value before[DC_SLOTS];
    unsigned n=(unsigned)p[4]|((unsigned)p[5]<<8);
    new_initialize(&s,&m,p,slot); memcpy(before,s.values,sizeof(before));
    s.async_gate.gate=0xa5a5a5a5u;
    CHECK(!run(&s,&m,p,n)); check_new_success(&s,&m,slot,p);
    for (unsigned i=0;i<DC_SLOTS;i++) if (i!=slot) CHECK(!memcmp(&before[i],&s.values[i],sizeof(before[i])));
    if (slot==DC_LAYOUT_OPTIONS_0144) {
        unsigned char previous[768]; memcpy(previous,s.layout_options.bank[0],768);
        for (unsigned i=0;i<768;i++) CHECK(s.layout_options.bank[1][i]==0xaa);
        CHECK(s.layout_options.active==0);
        p[8+23*32+28]^=0x80; m.source_calls=0;
        CHECK(!run(&s,&m,p,n)); check_new_success(&s,&m,slot,p);
        CHECK(s.layout_options.active==1 && !memcmp(previous,s.layout_options.bank[0],768));
    }
}
static void new_rejected(unsigned slot,unsigned char *p,unsigned n,int expected)
{
    struct dc_state s; struct mock m; struct dc_value before[DC_SLOTS];
    struct dc_layout_options options; struct dc_async_gate gate;
    new_initialize(&s,&m,p,slot); memcpy(before,s.values,sizeof(before)); options=s.layout_options; gate=s.async_gate;
    CHECK(run(&s,&m,p,n)==expected);
    CHECK(!memcmp(before,s.values,sizeof(before)) && !memcmp(&options,&s.layout_options,sizeof(options)));
    CHECK(!memcmp(&gate,&s.async_gate,sizeof(gate)) && !s.commits && !s.pending && !s.owner_bound);
    CHECK(s.main_source==(slot==DC_ASYNC_GATE_0500 ? 0x81cf6123U : 0U));
    CHECK(s.last.request_owner==DC_CALLER && !s.last.published && !s.uncertain);
    CHECK(!m.allocs && !m.sends && !m.request_frees && !m.reply_frees);
    CHECK(s.last.raw_bytes<=40 && s.last.bytes==(int)n);
}
static void new_command_cases(void)
{
    unsigned char p[DC_MAX_REQUEST+1];
    for (unsigned slot=DC_ASYNC_GATE_0500;slot<DC_SLOTS;slot++) {
        unsigned n=make(slot,p); new_success(slot,p);
        for (unsigned size=0;size<=DC_MAX_REQUEST+1;size++) if (size!=n) new_rejected(slot,p,size,DC_BAD);
        for (unsigned i=0;i<8;i++) { p[i]^=0x40; new_rejected(slot,p,n,DC_BAD); p[i]^=0x40; }
        p16(p+2,0x7777); new_rejected(slot,p,n,DC_BAD); make(slot,p);
    }
    for (unsigned value=0;value<256;value++) {
        for (unsigned byte=8;byte<10;byte++) {
            make(DC_CONTROL_015D,p);p[byte]=(unsigned char)value;
            if(value)new_rejected(DC_CONTROL_015D,p,10,DC_BAD);
        }
        for (unsigned byte=8;byte<16;byte++) {
            make(DC_COLOR_014E,p);p[byte]^=(unsigned char)value;
            if(value)new_rejected(DC_COLOR_014E,p,16,DC_BAD);
        }
        for (unsigned byte=8;byte<12;byte++) {
            make(DC_ADF_PATH_0301,p); p[byte]=(unsigned char)value;
            if (value) new_rejected(DC_ADF_PATH_0301,p,12,DC_BAD);
        }
        for (unsigned slot=DC_CONTROL_0170;slot<=DC_CONTROL_0110;slot++) {
            make(slot,p); p[8]=(unsigned char)value;
            if (value<=1) new_success(slot,p); else new_rejected(slot,p,10,DC_BAD);
            make(slot,p); p[9]=(unsigned char)value;
            if (value) new_rejected(slot,p,10,DC_BAD);
        }
        make(DC_MODE_0145,p); p[8]=(unsigned char)value;
        if (value<=1) new_success(DC_MODE_0145,p); else new_rejected(DC_MODE_0145,p,10,DC_BAD);
        make(DC_MODE_0145,p); p[9]=(unsigned char)value;
        if (value) new_rejected(DC_MODE_0145,p,10,DC_BAD);
        make(DC_ASYNC_GATE_0500,p); p[8]=(unsigned char)value;
        if (value==1) new_success(DC_ASYNC_GATE_0500,p); else new_rejected(DC_ASYNC_GATE_0500,p,10,DC_BAD);
        make(DC_ASYNC_GATE_0500,p); p[9]=(unsigned char)value;
        if (value) new_rejected(DC_ASYNC_GATE_0500,p,10,DC_BAD);
    }
    for (unsigned row=0;row<24;row++) {
        for (unsigned mode=0;mode<12;mode++) {
            make(DC_LAYOUT_OPTIONS_0144,p); unsigned char *r=p+8+row*32;
            int reject=0;
            r[0]=1; r[1]=0;
            switch (mode) {
            case 0:p16(r+8,641); reject=1;break;
            case 1:p16(r+10,481); reject=1;break;
            case 2:p16(r+16,641); reject=1;break;
            case 3:p16(r+18,481); reject=1;break;
            case 4:p16(r+4,65535); p16(r+8,1); reject=1;break;
            case 5:r[1]=2; reject=1;break;
            case 6:r[24]=4; reject=1;break;
            case 7:r[3]=8; reject=1;break;
            case 8:r[3]=22;break;
            case 9:r[0]=0x10; r[1]=r[3]=r[24]=255; memset(r+4,255,16);break;
            case 10:r[1]=1; memset(r+4,255,16);break;
            case 11:memset(r+4,0,16); r[20]=r[21]=255; p32(r+28,0xffffffffu);break;
            }
            if (reject) new_rejected(DC_LAYOUT_OPTIONS_0144,p,776,DC_BAD);
            else new_success(DC_LAYOUT_OPTIONS_0144,p);
        }
    }
    for (unsigned mask=0;mask<256;mask++) {
        make(DC_LAYOUT_OPTIONS_0144,p); p[8]=(unsigned char)mask; new_success(DC_LAYOUT_OPTIONS_0144,p);
    }
    for (unsigned mode=0;mode<4;mode++) {
        struct dc_state s; struct mock m;
        make(DC_ASYNC_GATE_0500,p); new_initialize(&s,&m,p,DC_ASYNC_GATE_0500);
        if (mode==0) s.main_source=0;
        if (mode==1) s.main_source++;
        if (mode==2) m.actor.exec_id++;
        if (mode==2) { s.owner_bound=1; s.owner=actor(); }
        CHECK(dc_dispatch(&s,&m.actor,mode==3,DC_QID,0x81cf6123,p,10,&mock_ops,&m)==(mode==0 ? DC_BUSY : DC_BAD));
        CHECK(!s.commits && !s.async_gate.known && !m.allocs && !m.request_frees);
    }
}
static void new_resource_guards(void)
{
    unsigned char p[DC_MAX_REQUEST]; make(DC_LAYOUT_OPTIONS_0144,p);
    for (unsigned mode=0;mode<12;mode++) {
        struct dc_state s; struct mock m;
        new_initialize(&s,&m,p,DC_LAYOUT_OPTIONS_0144);
        switch (mode) {
        case 0:s.values[DC_DEVICE_INFO_0165].known=0;break;
        case 1:s.values[DC_DEVICE_INFO_0165].payload[8]=0;break;
        case 2:p16(s.values[DC_DEVICE_INFO_0165].payload,800);p16(s.values[DC_DEVICE_INFO_0165].payload+2,600);break;
        case 3:p16(s.values[DC_DEVICE_INFO_0165].payload+4,640);p16(s.values[DC_DEVICE_INFO_0165].payload+6,480);
               s.values[DC_DEVICE_INFO_0165].payload[9]=1;break;
        case 4:s.layout_options.active=2;break;
        case 5:s.layout_options.known=2;break;
        case 6:s.layout_options.generation=8;break;
        case 7:s.layout_options.bytes=768;break;
        case 8:s.layout_options.records=24;break;
        case 9:s.layout_options.dirty_pending=1;break;
        case 10:s.layout_options.revision=1;break;
        case 11:s.layout_options.converted_bytes=767;break;
        }
        struct dc_layout_options before=s.layout_options; struct dc_value info=s.values[DC_DEVICE_INFO_0165];
        CHECK(run(&s,&m,p,776)==DC_BUSY && !s.commits && !m.allocs && !m.request_frees);
        CHECK(!memcmp(&before,&s.layout_options,sizeof(before)) && !memcmp(&info,&s.values[DC_DEVICE_INFO_0165],sizeof(info)));
    }
}
static void new_failure_cases(void)
{
    unsigned char p[DC_MAX_REQUEST];
    for (unsigned slot=DC_ASYNC_GATE_0500;slot<DC_SLOTS;slot++) for (unsigned previous=0;previous<2;previous++)
        for (unsigned mode=0;mode<21;mode++) {
            if (mode>=17 && mode<=19 && slot!=DC_LAYOUT_OPTIONS_0144) continue;
            if (mode==20 && slot!=DC_ASYNC_GATE_0500) continue;
            struct dc_state s; struct mock m; unsigned n=make(slot,p);
            new_initialize(&s,&m,p,slot);
            if (previous) { CHECK(!run(&s,&m,p,n)); memset(&m,0,sizeof(m)); m.state=&s; m.actor=actor(); m.request=p; }
            struct dc_layout_options options=s.layout_options; struct dc_async_gate gate=s.async_gate;
            struct dc_value before[DC_SLOTS]; memcpy(before,s.values,sizeof(before));
            switch (mode) {
            case 0:m.interrupt_at=1;break; case 1:m.queue_failure_at=1;m.queue_rc=-77;break;
            case 2:m.allocate_rc=-78;m.allocate_null=1;break; case 3:m.allocate_null=1;break;
            case 4:m.allocate_rc=-79;break; case 5:m.queue_failure_at=2;break;
            case 6:m.send_rc=-80;break; case 7:m.send_rc=-81;m.reply_free_rc=-82;break;
            case 8:m.request_free_rc=-83;break; case 9:m.interrupt_at=3;break;
            case 10:m.reenter=1;break; case 11:m.allocate_alias=1;break;
            case 12:m.interrupt_at=2;break; case 13:m.interrupt_reenter=1;break;
            case 14:case 15:case 16:
                m.queue_failure_at=1; m.queue_shape=(int)mode-13;
                if (slot==DC_ASYNC_GATE_0500 || slot==DC_YUV_READ_013E) m.queue_failure_waiters=2;
                break;
            case 17:m.corrupt_bank=1;break; case 18:m.corrupt_tail=1;break;
            case 19:m.corrupt_metadata=1;break; case 20:m.corrupt_gate=1;break;
            }
            CHECK(run(&s,&m,p,n)!=0);
            if (mode==8 || mode==9) {
                CHECK(s.commits==previous+1 && s.last.published && s.last.committed && s.uncertain && !s.last.rollback);
                CHECK(m.sends==1 && !m.reply_frees && s.last.reply_owner==DC_RECEIVER);
                CHECK(s.last.request_owner==(mode==8 ? DC_UNRESOLVED : DC_FREED));
                if (slot==DC_LAYOUT_OPTIONS_0144) check_layout(&s,p);
                else if (slot==DC_ASYNC_GATE_0500) CHECK(s.async_gate.gate==1 && s.async_gate.saved_source==0x81cf6123 && s.async_gate.revision==s.commits);
            } else {
                CHECK(s.commits==previous && s.last.rollback && !s.last.published && !s.pending);
                CHECK(!memcmp(before,s.values,sizeof(before)) && !memcmp(&options,&s.layout_options,sizeof(options)));
                CHECK(!memcmp(&gate,&s.async_gate,sizeof(gate)) && s.last.request_owner==DC_CALLER);
                CHECK(s.uncertain==(mode==7 || mode==11));
                if (mode==10 || mode==13) CHECK(m.reentry_rc==DC_BUSY);
                if (mode==11) CHECK(!m.reply_frees && s.last.reply_owner==DC_UNRESOLVED);
                if (mode>=17) CHECK(m.reply_frees==1 && !m.sends);
            }
            CHECK(m.request_frees==(mode==8 || mode==9));
        }
}
static void queue_waiter_cases(void)
{
    unsigned char p[DC_MAX_REQUEST];
    for (unsigned slot=0;slot<DC_SLOTS;slot++) if (has_reply(slot))
        for (int stage=1;stage<=2;stage++) for (unsigned shape=0;shape<6;shape++) {
            struct dc_state s; struct mock m; unsigned n=make(slot,p);
            new_initialize(&s,&m,p,slot);
            struct dc_value before[DC_SLOTS]; memcpy(before,s.values,sizeof(before));
            struct dc_layout_options options=s.layout_options; struct dc_async_gate gate=s.async_gate;
            if (shape) {
                m.queue_failure_at=stage; m.queue_failure_waiters=shape==2 ? 2 : 1;
                m.queue_shape=shape<=2 ? 1 : shape==3 ? 0 : shape==4 ? 2 : 3;
            }
            int accepted=!shape || (shape==1 && (slot==DC_ASYNC_GATE_0500 || slot==DC_YUV_READ_013E));
            CHECK(run(&s,&m,p,n)==(accepted ? 0 : DC_BUSY));
            if (accepted) {
                CHECK(s.commits==1 && s.last.published && m.queue_calls==2 && m.sends==1 && m.request_frees==1);
                if (slot==DC_ASYNC_GATE_0500 || slot==DC_LAYOUT_OPTIONS_0144) check_new_success(&s,&m,slot,p);
            } else {
                CHECK(!s.commits && s.last.rollback && !s.last.published && !m.sends && !m.request_frees && !s.uncertain);
                CHECK(!memcmp(before,s.values,sizeof(before)) && !memcmp(&options,&s.layout_options,sizeof(options)));
                CHECK(!memcmp(&gate,&s.async_gate,sizeof(gate)) && m.queue_calls==(unsigned)stage);
                CHECK(m.reply_frees==(unsigned)(stage==2));
            }
        }
}
static void dump_layout_fixture(void)
{
    unsigned char p[DC_MAX_REQUEST]; struct dc_state s; struct mock m;
    unsigned n=make(DC_LAYOUT_OPTIONS_0144,p); new_initialize(&s,&m,p,DC_LAYOUT_OPTIONS_0144);
    CHECK(!run(&s,&m,p,n)); check_layout(&s,p);
    fputs("{\"request\":\"",stdout); for (unsigned i=0;i<n;i++) printf("%02x",p[i]);
    fputs("\",\"bank\":\"",stdout); for (unsigned i=0;i<768;i++) printf("%02x",s.layout_options.bank[s.layout_options.active][i]);
    puts("\",\"bytes\":768,\"records\":24,\"native\":false}");
}
struct race { pthread_mutex_t lock; struct dc_state state; struct mock mock; unsigned char packet[DC_MAX_REQUEST]; int rc; };
static void *try_transaction(void *arg)
{
    struct race *r=arg;
    if (pthread_mutex_trylock(&r->lock)) { r->rc=DC_BUSY; return NULL; }
    r->rc=dc_dispatch(&r->state,&r->mock.actor,0,DC_QID,0x81cf6123,r->packet,10,&mock_ops,&r->mock);
    CHECK(!pthread_mutex_unlock(&r->lock)); return NULL;
}
static void concurrency(void)
{
    struct race r={.lock=PTHREAD_MUTEX_INITIALIZER}; pthread_t thread;
    make(DC_LUT,r.packet); initialize(&r.state,&r.mock,r.packet);
    CHECK(!pthread_mutex_lock(&r.lock)); CHECK(!pthread_create(&thread,NULL,try_transaction,&r));
    CHECK(!pthread_join(thread,NULL)); CHECK(r.rc==DC_BUSY && !r.state.commits);
    CHECK(!pthread_mutex_unlock(&r.lock)); CHECK(!pthread_create(&thread,NULL,try_transaction,&r));
    CHECK(!pthread_join(thread,NULL)); CHECK(r.rc==0 && r.state.commits==1);
    CHECK(!pthread_mutex_destroy(&r.lock));
}
static void failed_display_batch_cases(void)
{
    for(unsigned slot=DC_FAILED_FIRST;slot<DC_SLOTS;slot++) {
        unsigned char p[DC_MAX_REQUEST];unsigned n=make(slot,p);
        CHECK(dc_failed_contracts[slot-DC_FAILED_FIRST].command==((unsigned)p[2]|((unsigned)p[3]<<8)));
        CHECK(dc_failed_contracts[slot-DC_FAILED_FIRST].request_bytes==n);
        for(unsigned i=8;i<n;i++)p[i]=(unsigned char)(i*37+slot);
        new_success(slot,p);
        struct dc_state s;struct mock m;new_initialize(&s,&m,p,slot);
        struct dc_value before[DC_SLOTS];memcpy(before,s.values,sizeof before);m.mutate_request=1;
        CHECK(run(&s,&m,p,n)==DC_BAD && !s.last.published && !m.sends && m.reply_frees==1);
        CHECK(!memcmp(before,s.values,sizeof before) && !m.request_frees && !s.commits);
        CHECK(!s.fields.active && !s.fields.revision && !s.fields.pending);
        if(dc_fields_owned((unsigned)p[2]|((unsigned)p[3]<<8))) {
            n=make(slot,p);new_initialize(&s,&m,p,slot);m.corrupt_fields=1;
            CHECK(run(&s,&m,p,n)==DC_BAD && !s.last.published && !m.sends && m.reply_frees==1);
            CHECK(!s.fields.active && !s.fields.revision && !s.fields.pending && !s.commits);
        }
    }
}
static void scoped_yuv_failure_cases(void)
{
    static const dc_u32 sources[]={0x80946000u,0x80946114u,0x80946fffu,0x80945000u,0x80947000u};
    for(unsigned which=0;which<5;which++)for(unsigned slot=0;slot<DC_SLOTS;slot++) {
        unsigned char p[DC_MAX_REQUEST];struct dc_state s;struct mock m;struct dc_value value;
        unsigned n=make(slot,p);new_initialize(&s,&m,p,slot);
        int accepted=slot==DC_YUV_READ_013E && which<3;
        m.queue_failure_at=1;m.queue_shape=1;m.queue_failure_waiters=1;
        int rc=dc_dispatch(&s,&m.actor,0,DC_QID,sources[which],p,(int)n,&mock_ops,&m);
        CHECK(rc==(accepted ? 0:DC_BAD));
        if(accepted) {
            static const unsigned char expected[12]={13,32,0x3e,0x11,12,0,1,0x80,255,255,255,255};
            CHECK(s.last.published && s.last.request_owner==DC_FREED && m.reply_qid==sources[which]);
            CHECK(m.request_frees==1 && m.sends==1 && !memcmp(m.queued,expected,12));
            CHECK(!dc_readback(&s,slot,&value) && value.known && !value.bytes && value.scalar==~0u);
            CHECK(!s.main_source && !s.async_gate.known);
        } else CHECK(!s.commits && !m.allocs && !m.request_frees && !m.sends);
    }
}
int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"--layout-fixture")) { dump_layout_fixture(); return 0; }
    command_cases(); failure_cases(); device_info_configuration(); device_info_query_guards();
    ownership_and_actor(); successive_values_and_main(); osd_dynamic_source(); finite_configuration_guards();
    prior_value_rollback(); failed_display_batch_cases(); scoped_yuv_failure_cases(); new_command_cases(); new_resource_guards(); new_failure_cases(); queue_waiter_cases(); concurrency();
    printf("DISPLAY_CONTROL_HOST_PASS {\"assertions\":%u,\"transactions\":%u,\"commands\":%u,\"native\":false}\n",assertions,transactions,DC_SLOTS);
    return 0;
}
