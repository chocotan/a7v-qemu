// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "core.h"
static void put32(unsigned char *p,unsigned n) { unsigned i; for(i=0;i<4;i++)p[i]=(unsigned char)(n>>(8*i)); }
static void packet(unsigned char p[20],unsigned type,unsigned id,unsigned flags)
{ memset(p,0,20); p[0]=(unsigned char)type; p[1]=(unsigned char)(type>>8); put32(p+2,id); put32(p+6,flags); }
int main(void)
{
    struct kl_core *s=calloc(1,sizeof(*s)); unsigned char *a=malloc(KL_RAW_BYTES),*b=malloc(KL_RAW_BYTES),p[20],n[12],saved[8];
    const unsigned char *view; unsigned actual,i,records; unsigned long long seq;
    assert(s&&a&&b); kl_setup(s,a,b);
    assert(!kl_open(s,1)); assert(kl_open(s,2)==-EBUSY); assert(kl_initialize(s,2,100)==-EPERM);
    assert(!kl_initialize(s,1,100)); assert(a[0]==0&&a[2]==0x20&&a[8]==0xc0&&a[9]==0x3f&&a[16]==0xff);
    assert(kl_register(s,2,0x80026001,1)==-EPERM);
    assert(kl_register(s,1,0x80026001,0)==-ESTALE); assert(kl_register(s,1,0x80020001,1)==-ESTALE);
    assert(!kl_register(s,1,0x80026001,1)); assert(kl_notify_begin(s,1,n)==-ENODATA);
    packet(p,0x11e,0,0x10020); assert(!kl_ingest(s,p,20,100)); assert(s->records==1&&s->pending_count==0&&s->timer[0].active);
    assert(!kl_advance(s,650)); assert(s->timer[0].elapsed_ms==550);
    assert(kl_ingest(s,p,20,650)==-EALREADY); assert(kl_advance(s,649)==-ERANGE);
    packet(p,0x11e,0,0x20020); assert(!kl_ingest(s,p,20,1100)); assert(s->timer[0].elapsed_ms==1000&&!s->timer[0].active);
    assert(s->record[1].elapsed_ms==1000); assert(!kl_advance(s,1500)); assert(s->timer[0].elapsed_ms==1000);
    records=s->records; packet(p,0x113,0xc0003,0x2100);
    assert(kl_ingest(s,p,19,1500)==-EMSGSIZE); assert(kl_ingest(s,NULL,20,1500)==-EMSGSIZE);
    /* An unknown type is stored opaquely; the proven 0x113 id/level shape is still checked. */
    packet(p,0x113,0x30003,0x2100); assert(kl_ingest(s,p,20,1500)==-EOPNOTSUPP);
    assert(s->records==records);
    packet(p,0x113,0xc0003,0x2100); assert(!kl_ingest(s,p,20,1600));
    assert(s->records==3&&s->sequence==3&&s->pending_count==1);
    assert(!memcmp(s->record[2].input,p,20)); memcpy(saved,a+32,8);
    assert(!kl_notify_begin(s,1,n)); assert(!memcmp(n,p,10)&&!n[10]&&!n[11]);
    assert(kl_unregister(s,1)==-EBUSY); assert(kl_close(s,1,1700)==-EBUSY);
    assert(kl_notify_end(s,1,-EIO)==-EIO); assert(s->pending_count==1&&s->delivered==0&&!memcmp(a+32,saved,8));
    assert(!kl_notify_begin(s,1,n)); assert(!kl_notify_end(s,1,0)); assert(s->delivered==1&&!s->pending_count);
    assert(!kl_export(s,1,0,64,&view,&actual)); assert(actual==64&&!memcmp(view,a,64)); memcpy(saved,view+32,8);
    assert(kl_export(s,2,0,64,&view,&actual)==-EPERM); assert(kl_finish(s,2)==-EPERM);
    packet(p,0x113,0xe0003,0x2200); assert(!kl_ingest(s,p,20,1700));
    assert(!kl_export(s,1,0,64,&view,&actual)); assert(!memcmp(view+32,saved,8)&&view[4]==24&&a[4]==32);
    assert(kl_export(s,1,0,0,&view,&actual)==-EINVAL); assert(kl_export(s,1,0xffffffffU,8,&view,&actual)==-EINVAL);
    assert(kl_export(s,1,KL_RAW_BYTES-1,2,&view,&actual)==-EINVAL);
    assert(!kl_finish(s,1)); assert(!kl_export(s,1,0,64,&view,&actual)); assert(view[4]==32); assert(!kl_finish(s,1));
    assert(!kl_unregister(s,1)); assert(kl_notify_begin(s,1,n)==-ENOTCONN); assert(s->pending_count==1);
    assert(kl_register(s,1,0x80026001,0)==-ESTALE); assert(s->pending_count==1);
    assert(!kl_close(s,1,1800)); assert(!kl_open(s,2)); assert(!kl_initialize(s,2,1800)); assert(kl_register(s,1,0x80026001,1)==-EPERM);
    assert(!kl_register(s,2,0x80036002,1)); assert(!kl_notify_begin(s,2,n)); assert(!kl_notify_end(s,2,0));
    for(i=0;i<KL_PENDING;i++) { packet(p,0x113,0xc0004,0x2100); assert(!kl_ingest(s,p,20,1801+i)); }
    records=s->records; seq=s->sequence; assert(kl_ingest(s,p,20,2100)==-ENOSPC); assert(s->records==records&&s->sequence==seq&&s->pending_count==KL_PENDING);
    assert(!kl_known_command(0x80044a22)); assert(!kl_known_command(0));
    assert(kl_known_command(KL_INIT)&&kl_known_command(KL_NOTIFY)&&kl_known_command(KL_UNNOTIFY)&&kl_known_command(KL_SIZE)&&kl_known_command(KL_READ)&&kl_known_command(KL_FINISH));
    /* Unknown 20 byte record types are stored opaquely; only the 0x113 id/level shape is
     * proven, and a non-zero osal_snd_msg return aborts the AP in SendAsync. */
    records=s->records; seq=s->sequence;
    packet(p,0x2a,0xa0f02,0x40); assert(!kl_ingest(s,p,20,2150));
    packet(p,0x88,0x23061,0x80000040); assert(!kl_ingest(s,p,20,2151));
    assert(s->records==records+2&&s->sequence==seq+2&&s->last_error==0);
    packet(p,0x113,0x30003,0x2100); assert(kl_ingest(s,p,20,2152)==-EOPNOTSUPP);
    assert(s->records==records+2);
    assert(!kl_close(s,2,2200)); free(s); free(a); free(b); puts("KIKILOG_CORE_HOST_PASS"); return 0;
}
