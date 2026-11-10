/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"
static kl_u32 get32(const kl_u8 *p) { return (kl_u32)p[0]|(kl_u32)p[1]<<8|(kl_u32)p[2]<<16|(kl_u32)p[3]<<24; }
static void put32(kl_u8 *p, kl_u32 n) { unsigned i; for(i=0;i<4;i++)p[i]=(kl_u8)(n>>(8*i)); }
static int owned(struct kl_core *s, kl_u64 o) { return o && o==s->owner ? 0 : -EPERM; }
static int reject(struct kl_core *s,int e) { s->rejected++; s->last_error=e; return e; }
void kl_setup(struct kl_core *s,kl_u8 *raw,kl_u8 *snapshot)
{
    memset(s,0,sizeof(*s)); s->raw=raw; s->snapshot=snapshot;
    memset(raw,0xff,KL_RAW_BYTES); memset(raw,0,16);
    put32(raw,0x200000); put32(raw+8,0x3fc0);
}
int kl_open(struct kl_core *s,kl_u64 o)
{
    if(!o)return -EINVAL;
    if(s->owner)return -EBUSY;
    s->owner=o; s->epoch++; return 0;
}
int kl_advance(struct kl_core *s,kl_u64 now)
{
    unsigned i;
    if(now<s->last_ms)return -ERANGE;
    for(i=0;i<KL_TIMERS;i++) if(s->timer[i].active)
        s->timer[i].elapsed_ms=now-s->timer[i].start_ms;
    s->last_ms=now; return 0;
}
int kl_initialize(struct kl_core *s,kl_u64 o,kl_u64 now)
{
    int e=owned(s,o); if(e)return e;
    e=kl_advance(s,now); if(e)return e;
    s->initialized=1; return 0;
}
int kl_ingest(struct kl_core *s,const void *input,unsigned size,kl_u64 now)
{
    const kl_u8 *p=input; kl_u32 type,id,flags,key; int slot=-1,free_slot=-1;
    unsigned i; kl_u64 elapsed=0;
    if(!s->owner || !s->initialized)return reject(s,-ENODEV);
    if(!p || size!=20)return reject(s,-EMSGSIZE);
    type=(kl_u32)p[0]|(kl_u32)p[1]<<8; id=get32(p+2); flags=get32(p+6);
    if(now<s->last_ms)return reject(s,-ERANGE);
    if(type==0x11e && !id && (flags==0x10020 || flags==0x20020)) {
        key=type<<20;
        for(i=0;i<KL_TIMERS;i++) {
            if(s->timer[i].key==key)slot=(int)i;
            if(!s->timer[i].key && free_slot<0)free_slot=(int)i;
        }
        if(slot<0)slot=free_slot;
        if(slot<0)return reject(s,-ENOSPC);
        if(flags==0x10020 && s->timer[slot].active)return reject(s,-EALREADY);
        if(flags==0x20020 && !s->timer[slot].active)return reject(s,-ENOENT);
        if(flags==0x20020)elapsed=now-s->timer[slot].start_ms;
    } else if(type!=0x113) {
        /* Only 0x11e above carries timer semantics. Every other 20 byte record is stored
         * opaquely: the device answers -95 for the observed 0x2a and 0x88 records, and a
         * non-zero osal_snd_msg return aborts the AP in SendAsync (run 152926). */
    } else if(((id&0xf0000)!=0xc0000 && (id&0xf0000)!=0xe0000) ||
              id>0xfffff || (flags!=0x2100 && flags!=0x2200 && flags!=0x2010)) {
        /* The 0x113 user log is the one type whose id/level shape is proven. */
        return reject(s,-EOPNOTSUPP);
    }
    if(s->records==KL_RECORDS || ((flags&0x2000) && s->pending_count==KL_PENDING))
        return reject(s,-ENOSPC);
    kl_advance(s,now);
    if(slot>=0) {
        struct kl_timer *t=&s->timer[slot]; t->key=type<<20;
        if(flags==0x10020) { t->active=1; t->start_ms=now; t->elapsed_ms=0; }
        else { t->elapsed_ms=elapsed; t->active=0; }
    }
    memcpy(s->record[s->records].input,p,20);
    s->record[s->records].sequence=++s->sequence;
    s->record[s->records].time_ms=now;
    s->record[s->records].elapsed_ms=elapsed;
    put32(s->raw+16+s->records*8,id|(type<<20));
    /* Functional model time is monotonic milliseconds, not Sony wall-clock. */
    put32(s->raw+20+s->records*8,(kl_u32)(slot>=0 && flags==0x20020?elapsed:now));
    s->records++; put32(s->raw+4,s->records*8);
    if(flags&0x2000) {
        kl_u8 *n=s->pending[(s->pending_head+s->pending_count)%KL_PENDING];
        memcpy(n,p,10); n[10]=n[11]=0; s->pending_count++;
    }
    s->last_error=0; return 0;
}
int kl_register(struct kl_core *s,kl_u64 o,kl_u32 q,int live)
{
    int e=owned(s,o); if(e)return e;
    if(!s->initialized)return -ENODEV;
    if((q&0xf0008000U)!=0x80000000U || (q&0x7fff)<0x6000 || (q&0x7fff)>=0x7000 || !live)
        return reject(s,-ESTALE);
    if(s->inflight || (s->qid && s->qid!=q))return -EBUSY;
    s->qid=q; return 0;
}
int kl_unregister(struct kl_core *s,kl_u64 o)
{
    int e=owned(s,o); if(e)return e;
    if(s->inflight)return -EBUSY;
    s->qid=0; return 0;
}
int kl_notify_begin(struct kl_core *s,kl_u64 o,kl_u8 out[12])
{
    int e=owned(s,o); if(e)return e;
    if(!s->qid)return -ENOTCONN;
    if(s->inflight)return -EBUSY;
    if(!s->pending_count)return -ENODATA;
    memcpy(out,s->pending[s->pending_head],12); s->inflight=1; return 0;
}
int kl_notify_end(struct kl_core *s,kl_u64 o,int rc)
{
    int e=owned(s,o); if(e)return e;
    if(!s->inflight)return -EINVAL;
    s->inflight=0; s->last_error=rc;
    if(!rc) { s->pending_head=(s->pending_head+1)%KL_PENDING; s->pending_count--; s->delivered++; }
    return rc;
}
int kl_export(struct kl_core *s,kl_u64 o,kl_u32 off,kl_u32 count,const kl_u8 **view,kl_u32 *actual)
{
    int e=owned(s,o); if(e)return e;
    if(!s->initialized)return -ENODEV;
    if(!view || !actual || !count || off>=KL_RAW_BYTES || count>KL_RAW_BYTES ||
       (kl_u64)off+count>KL_RAW_BYTES)return -EINVAL;
    if(s->export_owner && s->export_owner!=o)return -EBUSY;
    if(!s->export_owner) { memcpy(s->snapshot,s->raw,KL_RAW_BYTES); s->export_owner=o; }
    *view=s->snapshot+off; *actual=count; return 0;
}
int kl_finish(struct kl_core *s,kl_u64 o)
{
    int e=owned(s,o); if(e)return e;
    if(s->export_owner && s->export_owner!=o)return -EPERM;
    s->export_owner=0; return 0;
}
int kl_close(struct kl_core *s,kl_u64 o,kl_u64 now)
{
    unsigned i; int e=owned(s,o); if(e)return e;
    if(s->inflight)return -EBUSY;
    e=kl_advance(s,now); if(e)return e;
    for(i=0;i<KL_TIMERS;i++)s->timer[i].active=0;
    s->qid=0; s->export_owner=0; s->initialized=0; s->owner=0; return 0;
}
int kl_known_command(kl_u32 c)
{
    switch(c) { case KL_INIT:case KL_NOTIFY:case KL_UNNOTIFY:case KL_SIZE:case KL_READ:case KL_FINISH:return 1;default:return 0; }
}
