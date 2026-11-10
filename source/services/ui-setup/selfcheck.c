/* SPDX-License-Identifier: GPL-2.0-only */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "abi.h"

static unsigned checks;
#define CHECK(x) do { assert(x); checks++; } while (0)
static int monotonic(void *ctx,m5_setup_u64 *out)
{
    struct timespec t;
    (void)ctx;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return -1;
    *out=(m5_setup_u64)t.tv_sec*1000000000ULL+(m5_setup_u64)t.tv_nsec;
    return 0;
}
static const unsigned char date[16]={0xea,7,11,7,12,0,0,0,0,0,0,0,1,0,0,0};
static const unsigned char zone[8]={0};
static const unsigned ids[3]={A7M5_UI_SETUP_REQUEST,A7M5_UI_SETUP_MIRROR,A7M5_UI_SETUP_GUIDE};
static struct m5_setup_actor actor={.leader=1,.mm=2,.start=3,.boot=4,.exec=5,.thread_start=6,.tgid=10,.tid=11};
static struct m5_setup_request ticket(unsigned op)
{
    struct m5_setup_request r={.version=1,.operation=M5_SETUP_CLOCK_BEGIN,.generation=7,
                               .bytes=32,.qid=A7M5_UI_SETUP_DATE_QID};
    r.data[0]=(unsigned char)op;
    return r;
}
struct backend { struct m5_setup_native *s; unsigned writes,fail_at; };
static int size_io(void *ctx,unsigned id) { (void)ctx; return a7m5_ui_setup_size(id); }
static int read_io(void *ctx,unsigned id,void *out,size_t n)
{
    struct backend *b=ctx;
    return a7m5_ui_setup_read(&b->s->setup,7,id,out,n);
}
static int write_io(void *ctx,unsigned id,const void *p,size_t n)
{
    struct backend *b=ctx;
    int rc=a7m5_ui_setup_write(&b->s->setup,7,id,p,n);
    return ++b->writes==b->fail_at ? -1:rc;
}
static void locale_checks(struct m5_setup_native *s)
{
    static const unsigned unknown[]={0x010d008eU,0x010d00b2U,0x010d0188U,0x010d018aU,
        0x82cf03ffU,0x02cf0400U,0x010d00beU,0x010d00c0U,0x02cf0004U,0x02cf0005U,0x02cf000eU};
    struct m5_ui_setup before, empty={0};
    struct m5_setup_request r, saved;
    m5_setup_u64 revision;
    unsigned i, value;
    unsigned char actual=0xa5, one=1, english=0;
    CHECK(a7m5_ui_setup_locale_init(&empty,A7M5_UI_SETUP_LOCALE_ENGLISH,7,1)==M5_SETUP_GENERATION);
    for (i=0;i<38;i++) {
        unsigned id=i<35 ? 0x010d008fU+i : i==35 ? 0x010d0189U : i==36 ? 0x02cf03ffU : 0x010d00bfU;
        before=s->setup;
        r=(struct m5_setup_request){.version=1,.operation=M5_SETUP_SIZE,.id=id,.generation=7};saved=r;
        CHECK(a7m5_ui_setup_size(id)==M5_SETUP_UNSUPPORTED);
        CHECK(m5_setup_backup(s,&r)==M5_SETUP_UNSUPPORTED && !memcmp(&r,&saved,sizeof(r)));
        CHECK(a7m5_ui_setup_read(&s->setup,7,id,&actual,1)==M5_SETUP_UNSUPPORTED && actual==0xa5);
        CHECK(a7m5_ui_setup_write(&s->setup,7,id,&english,1)==M5_SETUP_UNSUPPORTED);
        CHECK(!memcmp(&before,&s->setup,sizeof(before)));
    }
    before=s->setup;
    CHECK(a7m5_ui_setup_locale_init(&s->setup,"unknown",7,1)==M5_SETUP_INVALID);
    CHECK(a7m5_ui_setup_locale_init(&s->setup,A7M5_UI_SETUP_LOCALE_ENGLISH,8,1)==M5_SETUP_GENERATION);
    CHECK(a7m5_ui_setup_locale_init(&s->setup,A7M5_UI_SETUP_LOCALE_ENGLISH,7,0)==M5_SETUP_INVALID);
    CHECK(a7m5_ui_setup_locale_init(&s->setup,A7M5_UI_SETUP_LOCALE_ENGLISH,7,3)==M5_SETUP_INVALID);
    CHECK(!memcmp(&before,&s->setup,sizeof(before)));
    CHECK(!a7m5_ui_setup_locale_init(&s->setup,A7M5_UI_SETUP_LOCALE_ENGLISH,7,1));
    CHECK(s->setup.locale_initialized && s->setup.locale_enabled);
    for (i=0;i<38;i++) {
        unsigned id=i<35 ? 0x010d008fU+i : i==35 ? 0x010d0189U : i==36 ? 0x02cf03ffU : 0x010d00bfU;
        unsigned char expected=i==0 || i==37 ? 1 : i==36 ? 0 : 2;
        r=(struct m5_setup_request){.version=1,.operation=M5_SETUP_SIZE,.id=id,.generation=7};
        CHECK(!m5_setup_backup(s,&r) && r.result==1);
        r.operation=M5_SETUP_READ;r.bytes=1;r.data[0]=0xa5;
        CHECK(!m5_setup_backup(s,&r) && r.result==1 && r.data[0]==expected);
        CHECK(s->setup.locale[i]==expected);
        before=s->setup;r.operation=M5_SETUP_WRITE;r.data[0]=expected;saved=r;
        if (i!=36) CHECK(m5_setup_backup(s,&r)==M5_SETUP_UNSUPPORTED && !memcmp(&r,&saved,sizeof(r)) && !memcmp(&before,&s->setup,sizeof(before)));
        else CHECK(!m5_setup_backup(s,&r) && s->setup.revision==before.revision+1);
        before=s->setup;r.operation=M5_SETUP_READ;r.bytes=0;saved=r;
        CHECK(m5_setup_backup(s,&r)==M5_SETUP_INVALID && !memcmp(&r,&saved,sizeof(r)) && !memcmp(&before,&s->setup,sizeof(before)));
        CHECK(a7m5_ui_setup_read(&s->setup,7,id,s->setup.locale+i,1)==M5_SETUP_INVALID);
        CHECK(a7m5_ui_setup_write(&s->setup,7,id,s->setup.locale+i,1)==M5_SETUP_INVALID);
        CHECK(!memcmp(&before,&s->setup,sizeof(before)));
    }
    before=s->setup;
    CHECK(!a7m5_ui_setup_locale_init(&s->setup,A7M5_UI_SETUP_LOCALE_ENGLISH,7,1));
    CHECK(a7m5_ui_setup_locale_init(&s->setup,A7M5_UI_SETUP_LOCALE_ENGLISH,7,2)==M5_SETUP_GENERATION);
    CHECK(a7m5_ui_setup_locale_init(&s->setup,A7M5_UI_SETUP_LOCALE_DISABLED,7,0)==M5_SETUP_GENERATION);
    CHECK(m5_setup_backup(s,(struct m5_setup_request *)&s->setup)==M5_SETUP_INVALID);
    CHECK(!memcmp(&before,&s->setup,sizeof(before)));
    for (i=0;i<sizeof(unknown)/sizeof(unknown[0]);i++) {
        CHECK(a7m5_ui_setup_object_size(&s->setup,7,unknown[i])==M5_SETUP_UNSUPPORTED);
        CHECK(a7m5_ui_setup_read(&s->setup,7,unknown[i],&actual,1)==M5_SETUP_UNSUPPORTED && actual==0xa5);
        CHECK(a7m5_ui_setup_write(&s->setup,7,unknown[i],&english,1)==M5_SETUP_UNSUPPORTED);
    }
    for (value=1;value<=255;value++) {
        one=(unsigned char)value;
        CHECK(a7m5_ui_setup_write(&s->setup,7,0x02cf03ffU,&one,1)==M5_SETUP_INVALID);
        CHECK(!memcmp(&before,&s->setup,sizeof(before)));
    }
    CHECK(a7m5_ui_setup_read(&s->setup,8,0x02cf03ffU,&actual,1)==M5_SETUP_GENERATION);
    CHECK(a7m5_ui_setup_write(&s->setup,8,0x02cf03ffU,&english,1)==M5_SETUP_GENERATION);
    CHECK(a7m5_ui_setup_object_size(&s->setup,8,0x02cf03ffU)==M5_SETUP_GENERATION);
    CHECK(!memcmp(&before,&s->setup,sizeof(before)));
    revision=s->setup.revision;s->setup.revision=~(m5_setup_u64)0;before=s->setup;
    CHECK(a7m5_ui_setup_write(&s->setup,7,0x02cf03ffU,&english,1)==M5_SETUP_INVALID);
    CHECK(!memcmp(&before,&s->setup,sizeof(before)));s->setup.revision=revision;
    for (value=0;value<258;value++) {
        struct m5_ui_setup other={0};
        CHECK(!a7m5_ui_setup_init(&other,A7M5_UI_SETUP_PROFILE,9,s->setup.fields,date,zone,monotonic,NULL));
        before=other;
        if (value==1 || value==2) {
            CHECK(!a7m5_ui_setup_locale_init(&other,A7M5_UI_SETUP_LOCALE_ENGLISH,9,value));
            CHECK(a7m5_ui_setup_read(&other,9,0x010d00bfU,&actual,1)==1 && actual==value);
            CHECK(a7m5_ui_setup_write(&other,9,0x010d00bfU,&one,1)==M5_SETUP_UNSUPPORTED);
        } else {
            CHECK(a7m5_ui_setup_locale_init(&other,A7M5_UI_SETUP_LOCALE_ENGLISH,9,value)==M5_SETUP_INVALID);
            CHECK(!memcmp(&before,&other,sizeof(before)));
        }
    }
    {
        struct m5_ui_setup disabled={0};
        CHECK(!a7m5_ui_setup_init(&disabled,A7M5_UI_SETUP_PROFILE,9,s->setup.fields,date,zone,monotonic,NULL));
        CHECK(!a7m5_ui_setup_locale_init(&disabled,A7M5_UI_SETUP_LOCALE_DISABLED,9,999));
        CHECK(!a7m5_ui_setup_locale_init(&disabled,A7M5_UI_SETUP_LOCALE_DISABLED,9,0));
        before=disabled;
        CHECK(a7m5_ui_setup_locale_init(&disabled,A7M5_UI_SETUP_LOCALE_ENGLISH,9,1)==M5_SETUP_GENERATION);
        CHECK(a7m5_ui_setup_object_size(&disabled,9,0x02cf03ffU)==M5_SETUP_UNSUPPORTED);
        CHECK(!memcmp(&before,&disabled,sizeof(before)));
    }
}
static void media_checks(struct m5_setup_native *s)
{
    static const unsigned support[]={0x00cf0400U,0x00cf0401U,0x00cf0402U,0x00cf0404U,
        0x00cf0405U,0x00cf0406U,0x00cf0407U,0x00cf0408U,0x00cf0409U,0x00cf040aU,
        0x00cf040bU,0x00cf040cU,0x00cf040dU,0x00cf040eU,0x010d006cU,0x010d0085U,0x0115005bU};
    static const unsigned bad_ids[]={0x00ceffffU,0x00cf0403U,0x00cf040fU,0x0115005aU,0xffffffffU};
    struct m5_ui_setup before=s->setup;
    unsigned char actual=0xa5,raw[64],chunk[32],snapshot[32];
    unsigned slot,i,id;
    CHECK(a7m5_ui_setup_read(&s->setup,7,A7M5_UI_SETUP_MEDIA_BASE,&actual,1)==M5_SETUP_UNSUPPORTED && actual==0xa5);
    CHECK(a7m5_ui_setup_media_chunk(&s->setup,7,A7M5_UI_SETUP_MEDIA_BASE,chunk,32)==M5_SETUP_UNSUPPORTED);
    CHECK(a7m5_ui_setup_media_init(&s->setup,"unknown",7)==M5_SETUP_INVALID);
    CHECK(a7m5_ui_setup_media_init(&s->setup,A7M5_UI_SETUP_MEDIA_SIMULATED,8)==M5_SETUP_GENERATION);
    CHECK(!memcmp(&before,&s->setup,sizeof(before)));
    CHECK(!a7m5_ui_setup_media_init(&s->setup,A7M5_UI_SETUP_MEDIA_SIMULATED,7));
    before=s->setup;
    CHECK(!a7m5_ui_setup_media_init(&s->setup,A7M5_UI_SETUP_MEDIA_SIMULATED,7));
    CHECK(a7m5_ui_setup_media_init(&s->setup,A7M5_UI_SETUP_MEDIA_DISABLED,7)==M5_SETUP_GENERATION);
    CHECK(!memcmp(&before,&s->setup,sizeof(before)));
    for (slot=0;slot<16;slot++) {
        id=A7M5_UI_SETUP_MEDIA_BASE+slot*64;
        for (i=0;i<64;i++) {
            CHECK(a7m5_ui_setup_object_size(&s->setup,7,id+i)==1);
            CHECK(a7m5_ui_setup_read(&s->setup,7,id+i,raw+i,1)==1);
            CHECK(raw[i]==(slot<2 ? s->setup.media_config[slot*64+i]:0));
            CHECK(a7m5_ui_setup_write(&s->setup,7,id+i,raw+i,1)==M5_SETUP_UNSUPPORTED);
        }
        for (i=0;i<2;i++) {
            struct m5_setup_request r={.version=1,.operation=M5_SETUP_MEDIA_READ,
                .id=id+i*32,.bytes=32,.generation=7};
            CHECK(a7m5_ui_setup_media_chunk(&s->setup,7,id+i*32,chunk,32)==32);
            CHECK(!memcmp(chunk,raw+i*32,32));
            CHECK(!m5_setup_backup(s,&r) && r.result==32 && !memcmp(r.data,chunk,32));
        }
        if (slot<2) {
            unsigned logical=(unsigned)raw[0]|((unsigned)raw[1]<<8)|((unsigned)raw[2]<<16)|((unsigned)raw[3]<<24);
            CHECK(logical==A7M5_UI_SETUP_MEDIA_ID+slot && logical!=0);
            CHECK(((unsigned)raw[4]|((unsigned)raw[5]<<8))==A7M5_UI_SETUP_MEDIA_DEVICE);
            for (i=0;i<128;i++) CHECK(((raw[11+i/8]>>(i%8))&1)==(i==(slot ? 9U:8U) || i==39));
        }
    }
    for (i=0;i<sizeof(support)/sizeof(support[0]);i++) {
        unsigned char value=support[i]==0x00cf0404U || support[i]==0x00cf0408U || support[i]==0x00cf040aU || support[i]==0x010d006cU ? 1:
                            support[i]==0x010d0085U || support[i]==0x0115005bU ? 2:0;
        actual=0xa5;
        CHECK(a7m5_ui_setup_read(&s->setup,7,support[i],&actual,1)==1 && actual==value);
        CHECK(a7m5_ui_setup_write(&s->setup,7,support[i],&value,1)==M5_SETUP_UNSUPPORTED);
    }
    for (i=0;i<sizeof(bad_ids)/sizeof(bad_ids[0]);i++) {
        actual=0xa5;
        CHECK(a7m5_ui_setup_object_size(&s->setup,7,bad_ids[i])==M5_SETUP_UNSUPPORTED);
        CHECK(a7m5_ui_setup_read(&s->setup,7,bad_ids[i],&actual,1)==M5_SETUP_UNSUPPORTED && actual==0xa5);
    }
    memset(chunk,0xa5,sizeof(chunk));memcpy(snapshot,chunk,sizeof(chunk));
    CHECK(a7m5_ui_setup_media_chunk(&s->setup,8,A7M5_UI_SETUP_MEDIA_BASE,chunk,32)==M5_SETUP_GENERATION);
    CHECK(a7m5_ui_setup_media_chunk(&s->setup,7,A7M5_UI_SETUP_MEDIA_BASE+1,chunk,32)==M5_SETUP_INVALID);
    CHECK(a7m5_ui_setup_media_chunk(&s->setup,7,A7M5_UI_SETUP_MEDIA_BASE+1024,chunk,32)==M5_SETUP_INVALID);
    CHECK(a7m5_ui_setup_media_chunk(&s->setup,7,0xffffffffU,chunk,32)==M5_SETUP_INVALID);
    CHECK(a7m5_ui_setup_media_chunk(&s->setup,7,A7M5_UI_SETUP_MEDIA_BASE,chunk,31)==M5_SETUP_INVALID);
    CHECK(a7m5_ui_setup_media_chunk(&s->setup,7,A7M5_UI_SETUP_MEDIA_BASE,chunk,33)==M5_SETUP_INVALID);
    CHECK(!memcmp(chunk,snapshot,sizeof(chunk)) && !memcmp(&s->setup,&before,sizeof(before)));
    {
        struct { unsigned char prefix[32];struct m5_ui_setup setup;unsigned char suffix[32]; } guarded={0},saved;
        guarded.setup=s->setup;saved=guarded;
        CHECK(a7m5_ui_setup_media_chunk(&guarded.setup,7,A7M5_UI_SETUP_MEDIA_BASE,guarded.prefix+16,32)==M5_SETUP_INVALID);
        CHECK(a7m5_ui_setup_media_chunk(&guarded.setup,7,A7M5_UI_SETUP_MEDIA_BASE,&guarded.setup,32)==M5_SETUP_INVALID);
        CHECK(!memcmp(&guarded,&saved,sizeof(guarded)));
    }
    {
        struct m5_ui_setup disabled={0};const unsigned char fields[3]={0,0,1};
        CHECK(!a7m5_ui_setup_init(&disabled,A7M5_UI_SETUP_PROFILE,9,fields,date,zone,monotonic,NULL));
        CHECK(!a7m5_ui_setup_media_init(&disabled,A7M5_UI_SETUP_MEDIA_DISABLED,9));
        CHECK(a7m5_ui_setup_media_init(&disabled,A7M5_UI_SETUP_MEDIA_SIMULATED,9)==M5_SETUP_GENERATION);
        CHECK(a7m5_ui_setup_object_size(&disabled,9,A7M5_UI_SETUP_MEDIA_BASE)==M5_SETUP_UNSUPPORTED);
    }
}
int main(void)
{
    struct m5_setup_native s={0};
    const unsigned char initial[3]={0,0,1};
    struct m5_setup_request r,t;
    struct m5_ui_setup before;
    unsigned i,j;
    unsigned char guarded[64],snapshot[64];
    struct m5_setup_actor changed;
    CHECK(sizeof(r)==72);
    CHECK(!a7m5_ui_setup_init(&s.setup,A7M5_UI_SETUP_PROFILE,7,initial,date,zone,monotonic,NULL));
    CHECK(m5_setup_bind(&s,&actor,0)!=0 && !s.bound);
    CHECK(!m5_setup_bind(&s,&actor,1));
    changed=actor; changed.tid++; CHECK(!m5_setup_bind(&s,&changed,1));
    changed.exec++; CHECK(m5_setup_bind(&s,&changed,1)!=0);
    for (i=0;i<3;i++) {
        r=(struct m5_setup_request){.version=1,.operation=M5_SETUP_SIZE,.id=ids[i],.generation=7};
        CHECK(!m5_setup_backup(&s,&r) && r.result==1);
        r.operation=M5_SETUP_READ;r.bytes=1;
        CHECK(!m5_setup_backup(&s,&r) && r.result==1 && r.data[0]==initial[i]);
        for (j=0;j<3;j++) {
            r.operation=M5_SETUP_WRITE;r.data[0]=(unsigned char)(j%2);
            CHECK(!m5_setup_backup(&s,&r) && r.result==1);
            r.operation=M5_SETUP_READ;r.data[0]=255;
            CHECK(!m5_setup_backup(&s,&r) && r.data[0]==j%2);
        }
        before=s.setup;r.operation=M5_SETUP_WRITE;r.data[0]=2;
        CHECK(m5_setup_backup(&s,&r)!=0 && !memcmp(&before,&s.setup,sizeof(before)));
        r.data[0]=1;r.bytes=2;
        CHECK(m5_setup_backup(&s,&r)!=0 && !memcmp(&before,&s.setup,sizeof(before)));
        r.bytes=1;r.generation=8;CHECK(m5_setup_backup(&s,&r)!=0);
        r.generation=7;r.id++;CHECK(m5_setup_backup(&s,&r)!=0);
    }
    locale_checks(&s);
    media_checks(&s);
    for (i=0;i<5;i++) {
        t=ticket(2);memset(guarded,0xa5,sizeof(guarded));memcpy(guarded+16,t.data,32);
        memcpy(snapshot,guarded,sizeof(guarded));before=s.setup;
        if (i==0)t.qid|=0x80000000U;
        if (i==1)t.source=1;
        if (i==2)t.generation=8;
        if (i==3)t.data[0]=0;
        changed=actor;if (i==4)changed.mm++;
        CHECK(m5_setup_clock(&s,&changed,A7M5_UI_SETUP_DATE_QID,0,guarded+16,32,&t)!=0);
        CHECK(guarded[18]==0 && guarded[19]==0xfc);
        snapshot[18]=0;snapshot[19]=0xfc;
        CHECK(!memcmp(snapshot,guarded,64) && !memcmp(&before,&s.setup,sizeof(before)));
    }
    for (i=0;i<6;i++) {
        t=ticket(i==0 ? 3:0);memcpy(t.data+4,date,16);memcpy(t.data+20,zone,8);t.data[28]=1;
        if (i==1)t.data[28]=4;
        if (i==2)t.data[16]=3;
        if (i==3)t.data[4]=0;
        if (i==4)t.data[0]=1;
        if (i==5)t.data[28]=8;
        memcpy(guarded+16,t.data,32);before=s.setup;
        CHECK(m5_setup_clock(&s,&actor,t.qid,0,guarded+16,32,&t)!=0);
        CHECK(guarded[18]==0 && guarded[19]==0xfc && !memcmp(&before,&s.setup,sizeof(before)));
    }
    t=ticket(2);memcpy(guarded+16,t.data,32);before=s.setup;
    CHECK(m5_setup_clock(&s,&actor,t.qid,0,guarded+16,31,&t)!=0);
    CHECK(guarded[18]==0 && guarded[19]==0xfc && !memcmp(&before,&s.setup,sizeof(before)));
    memcpy(guarded+16,t.data,32);
    CHECK(!m5_setup_clock(&s,&actor,t.qid,0,guarded+16,32,&t));
    {
        unsigned first=(unsigned)guarded[28]|((unsigned)guarded[29]<<8);
        struct timespec wait={0,35000000};
        CHECK(!nanosleep(&wait,NULL));memcpy(guarded+16,t.data,32);
        CHECK(!m5_setup_clock(&s,&actor,t.qid,0,guarded+16,32,&t));
        CHECK(((unsigned)guarded[28]|((unsigned)guarded[29]<<8))>=first+20);
    }
    t=ticket(0);memcpy(t.data+4,date,16);t.data[28]=2;
    memcpy(guarded+16,t.data,32);
    CHECK(!m5_setup_clock(&s,&actor,t.qid,0,guarded+16,32,&t));
    for (i=1;i<=3;i++) {
        struct backend b={&s,0,i};
        struct m5_setup_backup_io io={&b,7,size_io,read_io,write_io};
        struct m5_setup_undo undo={0};
        before=s.setup;
        CHECK(a7m5_ui_setup_complete(&io,&undo)==M5_SETUP_IO);
        CHECK(!undo.valid && !memcmp(s.setup.fields,before.fields,3));
    }
    memset(guarded,0x5a,sizeof(guarded));memcpy(snapshot,guarded,64);
    CHECK(m5_setup_clock(&s,&actor,t.qid,0,guarded+16,2,&t)==M5_SETUP_ROLLBACK);
    CHECK(s.fatal && !memcmp(guarded,snapshot,64));
    printf("UI_SETUP_NATIVE_HOST_PASS checks=%u real_monotonic=1 rollback=1 locale_count=38 current=0 summer1_or_2=1 vm_started=0\n",checks);
    return 0;
}
