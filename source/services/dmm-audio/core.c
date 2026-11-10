/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"

static unsigned get16(const void *p)
{ const unsigned char *b=p; return (unsigned)b[0]|((unsigned)b[1]<<8); }
static da_u32 get32(const void *p)
{ const unsigned char *b=p; return (da_u32)b[0]|((da_u32)b[1]<<8)|((da_u32)b[2]<<16)|((da_u32)b[3]<<24); }
static void put16(void *p,unsigned v)
{ unsigned char *b=p; b[0]=(unsigned char)v; b[1]=(unsigned char)(v>>8); }
static void put32(void *p,da_u32 v)
{ unsigned char *b=p; unsigned i; for (i=0;i<4;i++) b[i]=(unsigned char)(v>>(8*i)); }
static void put64(void *p,da_u64 v)
{ unsigned char *b=p; unsigned i; for (i=0;i<8;i++) b[i]=(unsigned char)(v>>(8*i)); }
static int actor_valid(const struct da_actor *a)
{ return a && a->tgid && a->is_im==1 && a->start_time && a->start_boottime && a->leader_cookie && a->mm_cookie; }
int da_actor_equal(const struct da_actor *a,const struct da_actor *b)
{
    return actor_valid(a) && actor_valid(b) && a->tgid==b->tgid && a->start_time==b->start_time &&
        a->start_boottime==b->start_boottime && a->self_exec_id==b->self_exec_id &&
        a->leader_cookie==b->leader_cookie && a->mm_cookie==b->mm_cookie;
}
static int overlap(da_u64 a,da_u64 n,da_u64 b,da_u64 m)
{ return a<b+m && b<a+n; }
int da_layout_valid(da_u64 base,da_u64 bytes,const struct da_span *forbidden,unsigned count)
{
    unsigned i;
    if (bytes!=DA_RESERVED || base<DA_DDR_BEGIN || base>DA_DDR_END-bytes ||
        (base&(DA_PAGE_BYTES-1)) || (count && !forbidden)) return DA_BAD;
    for (i=0;i<count;i++) {
        if (!forbidden[i].bytes || forbidden[i].physical>~(da_u64)0-forbidden[i].bytes ||
            overlap(base,bytes,forbidden[i].physical,forbidden[i].bytes)) return DA_BAD;
    }
    return 0;
}
int da_initialize(struct da_state *s,da_u64 instance,const char *model,unsigned mode,
                  da_u64 base,da_u64 bytes,const struct da_span *forbidden,unsigned count)
{
    /* The explicit functional cold model uses selector0/mode0, never native mode0xff. */
    if (!s || s->initialized || !instance || !model || strcmp(model,DA_MODEL) || mode ||
        da_layout_valid(base,bytes,forbidden,count)) return DA_BAD;
    memset(s,0,sizeof(*s)); s->instance=instance; s->base=base; s->span_bytes=bytes; s->initialized=1; return 0;
}
int da_request_valid(da_u32 qid,da_u32 source,int synchronous,const void *body,int bytes)
{
    const unsigned char *p=body; unsigned i;
    if (!p || bytes!=40 || synchronous || qid!=DA_QID) return DA_BAD;
    if (get16(p)==0x18) {
        if (source<0x81cf6000u || source>0x81cf6fffu || get16(p+2) || get32(p+4)!=0x00050b58u) return DA_BAD;
        for (i=8;i<40;i++) if (p[i]) return DA_BAD;
        return 0;
    }
    if (get16(p)==0x2a) {
        da_u32 h=get32(p+8);
        if (source<0x82826000u || source>0x82826fffu || h>0xffffu || !(h&0x8000u) ||
            !(h&0x7c00u) || (h&0x3ffu)>=DA_SLOTS) return DA_BAD;
        for (i=2;i<40;i++) if ((i<8 || i>=12) && p[i]) return DA_BAD;
        return 0;
    }
    if (source<0x81cf6000u || source>0x81cf6fffu || get16(p)!=0x20 || get16(p+2) ||
        (get32(p+4)!=DA_UNIT && get32(p+4)!=0x062au) || get32(p+8) || get32(p+12)!=0xffffffffu || get32(p+16) ||
        get16(p+20) || get16(p+22)!=1) return DA_BAD;
    /* +24..39 is a builder format constraint; the original raw log captured only 36B. */
    for (i=24;i<40;i++) if (p[i]) return DA_BAD;
    return 0;
}
int da_pcm_footprint(da_u64 length,da_u64 *actual,da_u64 *reported)
{
    da_u64 r,a,b;
    if (!actual || !reported || (length&1) || length>(~(da_u64)0-0x320)/2) return DA_BAD;
    r=(2*(length+0x110))&255; a=2*length+0x320-r;
    b=2*(length+0x110)+(r ? 256-r : 0);
    *actual=a; *reported=b; return 0;
}
int da_audio_span_valid(da_u64 ap_bytes,da_u64 cp_bytes,da_u64 pcm16_bytes)
{
    da_u64 actual,reported;
    if (cp_bytes!=DA_BYTES || ap_bytes<cp_bytes || da_pcm_footprint(pcm16_bytes,&actual,&reported) ||
        actual>ap_bytes) return DA_BAD;
    return 0;
}
static int memory_ops(const struct da_ops *o) { return o && o->map && o->unmap; }
static int service_ops(const struct da_ops *o)
{ return memory_ops(o) && o->queue && o->allocate && o->source && o->send && o->release && o->interrupted; }
static int owner(const struct da_state *s,const struct da_actor *a)
{ return s && s->initialized && actor_valid(a) && (!s->actor_bound || da_actor_equal(&s->actor,a)); }
static int lease_equal(const struct da_lease *a,const struct da_lease *b)
{
    return a && b && a->instance==b->instance && a->serial==b->serial && a->physical==b->physical &&
        a->bytes==b->bytes && a->handle==b->handle && a->slot==b->slot;
}
static int claim(struct da_state *s,const struct da_actor *a,const struct da_ops *o,void *c,struct da_lease *out)
{
    struct da_slot *slot; struct da_lease lease; void *view=NULL;
    unsigned i,j; int rc;
    if (!owner(s,a) || !memory_ops(o) || !out || s->stopped || s->serial==~(da_u64)0) return DA_BAD;
    for (i=0;i<DA_SLOTS;i++) if (!s->slot[i].active && s->slot[i].generation<31) break;
    if (i==DA_SLOTS) return DA_BUSY;
    slot=&s->slot[i];
    lease=(struct da_lease){s->instance,++s->serial,s->base+(da_u64)i*DA_VIEW,DA_VIEW,
                           0x8000u|((slot->generation+1)<<10)|i,i};
    rc=o->map(c,lease.physical,DA_VIEW,&view);
    if (view) {
        slot->view=view; slot->lease=lease; slot->active=1; slot->generation++;
        if (!s->actor_bound) { s->actor=*a; s->actor_bound=1; }
    }
    if (rc || !view || s->stopped) {
        if (view && o->unmap(c,view,DA_VIEW)) { s->stopped=1; return DA_STOPPED; }
        slot->view=NULL; slot->active=0; return rc ? rc : s->stopped ? DA_STOPPED : DA_BAD;
    }
    /* Distinct physical leases must not silently map the same owned CPU view. */
    for (j=0;j<DA_SLOTS;j++) if (j!=i && s->slot[j].active) {
        da_u64 x=(da_u64)(unsigned long)view,y=(da_u64)(unsigned long)s->slot[j].view;
        if (x>~(da_u64)0-DA_VIEW || overlap(x,DA_VIEW,y,DA_VIEW)) {
            /* A conflicting view may be the older live mapping; never unmap either on guesswork. */
            s->stopped=1; return DA_STOPPED;
        }
    }
    if ((da_u64)(unsigned long)view>~(da_u64)0-DA_VIEW) {
        if (o->unmap(c,view,DA_VIEW)) { s->stopped=1; return DA_STOPPED; }
        slot->view=NULL; slot->active=0; return DA_BAD;
    }
    memset(view,0,DA_VIEW);
    /* Read every initialized byte, including page padding and the PCM extra 256B. */
    for (j=0;j<DA_VIEW;j++) if (((volatile unsigned char *)view)[j]) { s->stopped=1; return DA_STOPPED; }
    *out=lease; return 0;
}
int da_claim(struct da_state *s,const struct da_actor *a,const struct da_ops *o,void *c,struct da_lease *out)
{
    int rc;
    if (!s) return DA_BAD;
    if (s->pending) { s->stopped=1; return DA_BUSY; }
    s->pending=1; rc=claim(s,a,o,c,out); s->pending=0; return rc;
}
int da_resolve(struct da_state *s,const struct da_actor *a,const struct da_lease *lease,da_u64 off,size_t bytes,void **out)
{
    struct da_slot *slot;
    if (!owner(s,a) || !s->actor_bound || !lease || !out || lease->slot>=DA_SLOTS || s->stopped) return DA_BAD;
    slot=&s->slot[lease->slot];
    if (!slot->active || !slot->view || !lease_equal(lease,&slot->lease) ||
        off>lease->bytes || bytes>lease->bytes-off) return DA_BAD;
    *out=(unsigned char *)slot->view+(size_t)off; return 0;
}
int da_write(struct da_state *s,const struct da_actor *a,const struct da_lease *l,da_u64 off,const void *data,size_t bytes)
{
    void *p; int rc;
    if (!data || !bytes) return DA_BAD;
    rc=da_resolve(s,a,l,off,bytes,&p); if (rc) return rc;
    if (data!=p && ((da_u64)(unsigned long)data>~(da_u64)0-bytes ||
        overlap((da_u64)(unsigned long)data,bytes,(da_u64)(unsigned long)p,bytes))) return DA_BAD;
    if (data==p) return 0;
    memcpy(p,data,bytes); return memcmp(p,data,bytes) ? DA_BAD : 0;
}
int da_read(struct da_state *s,const struct da_actor *a,const struct da_lease *l,da_u64 off,void *out,size_t bytes)
{
    void *p; int rc;
    if (!out || !bytes) return DA_BAD;
    rc=da_resolve(s,a,l,off,bytes,&p); if (rc) return rc;
    memmove(out,p,bytes); return 0;
}
static int release_lease(struct da_state *s,const struct da_actor *a,const struct da_lease *lease,
                         const struct da_ops *o,void *c)
{
    struct da_slot *slot; int rc;
    if (!owner(s,a) || !s->actor_bound || !memory_ops(o) || !lease || lease->slot>=DA_SLOTS) return DA_BAD;
    slot=&s->slot[lease->slot];
    if (!slot->active || !lease_equal(lease,&slot->lease) || slot->published) return DA_BUSY;
    rc=o->unmap(c,slot->view,DA_VIEW);
    if (rc) { s->stopped=1; return rc; }
    slot->view=NULL; slot->active=0; return 0;
}
int da_release_unpublished(struct da_state *s,const struct da_actor *a,const struct da_lease *lease,
                            const struct da_ops *o,void *c)
{
    int rc;
    if (!s) return DA_BAD;
    if (s->pending) { s->stopped=1; return DA_BUSY; }
    s->pending=1; rc=release_lease(s,a,lease,o,c); s->pending=0; return rc;
}
static void record(struct da_state *s,struct da_record *r,const struct da_actor *a,int sync,
                   da_u32 qid,da_u32 source,void *body,int bytes)
{
    memset(r,0,sizeof(*r)); r->sequence=++s->requests;
    if (a) r->actor=*a;
    r->qid=qid; r->source=source; r->size=bytes; r->synchronous=sync;
    r->request_pointer=(da_u64)(unsigned long)body; r->request_owner=body ? DA_CALLER : DA_NONE;
    r->map_rc=r->unmap_rc=r->queue_rc=r->allocate_rc=r->send_rc=r->request_free_rc=r->reply_free_rc=DA_NOT_CALLED;
    r->raw_bytes=body && bytes>0 ? (bytes<40 ? (unsigned)bytes : 40u) : 0;
    if (r->raw_bytes) memcpy(r->raw,body,r->raw_bytes);
}
static int failed(struct da_state *s,struct da_record *r,int rc,int stop)
{
    r->error=rc; s->rejected++;
    if (stop) { if (!s->first_failure.sequence) s->first_failure=*r; s->stopped=1; }
    s->last=*r; return rc;
}
int da_refuse(struct da_state *s,const struct da_actor *a,int sync,da_u32 qid,da_u32 source,
              void *body,int bytes,int error)
{
    struct da_record r;
    if (!s) return DA_BAD;
    record(s,&r,a,sync,qid,source,body,bytes);
    return failed(s,&r,error ? error : DA_BAD,1);
}
int da_native_dispatch(struct da_state *s,const struct da_actor *a,int sync,da_u32 qid,da_u32 source,
                       void *body,int bytes,const struct da_ops *o,void *c)
{ return da_dispatch(s,a,sync,qid,source,body,bytes,o,c); }
static int query_lease(struct da_state *s,da_u32 handle,struct da_lease *out)
{
    unsigned index=handle&0x3ffu;
    struct da_slot *slot;
    if (!s->actor_bound || index>=DA_SLOTS) return DA_BAD;
    slot=&s->slot[index];
    if (!slot->active || !slot->published || !slot->view || slot->lease.handle!=handle ||
        slot->generation!=((handle>>10)&31) || slot->lease.instance!=s->instance || !slot->lease.serial ||
        slot->lease.slot!=index || slot->lease.physical!=s->base+(da_u64)index*DA_VIEW ||
        slot->lease.bytes!=DA_VIEW) return DA_BAD;
    *out=slot->lease; return 0;
}
static int queue_empty(const struct da_ops *o,void *c,da_u32 qid)
{
    struct da_queue q={0}; int rc=o->queue(c,qid,&q);
    return rc ? rc : q.queued || q.async_callbacks || q.broadcast || q.sync_callback ? DA_BUSY : 0;
}
int da_dispatch(struct da_state *s,const struct da_actor *a,int sync,da_u32 qid,da_u32 source,
                void *body,int bytes,const struct da_ops *o,void *c)
{
    struct da_record r; void *reply=NULL; int rc,cleanup,new_lease=0,unit_unavailable;
    if (!s || !service_ops(o)) return DA_BAD;
    record(s,&r,a,sync,qid,source,body,bytes);
    if (qid!=DA_QID) return failed(s,&r,DA_BAD,0);
    if (s->pending) return failed(s,&r,DA_BUSY,1);
    if (s->stopped) return failed(s,&r,DA_STOPPED,0);
    if (!owner(s,a) || da_request_valid(qid,source,sync,body,bytes))
        return failed(s,&r,DA_BAD,1);
    s->pending=1;
    unit_unavailable=get16(body)==0x18 ||
        (get16(body)==0x20 && get32((unsigned char *)body+4)==0x062au);
    r.queue_rc=queue_empty(o,c,source); rc=r.queue_rc; if (rc) goto done;
    if (unit_unavailable) {
        /* Explicit negative resource query: no invented unit size or lease. */
        put16(r.reply,get16(body)|0x8000u); put16(r.reply+2,0xfc00);
        put32(r.reply+4,get32((unsigned char *)body+4));
    } else if (get16(body)==0x20) {
        r.map_rc=claim(s,a,o,c,&r.lease); rc=r.map_rc; if (rc) goto done;
        new_lease=1;
    } else {
        rc=query_lease(s,get32((unsigned char *)body+8),&r.lease); if (rc) goto done;
    }
    if (!unit_unavailable) {
        put16(r.reply,get16(body)|0x8000u); put16(r.reply+8,1); put32(r.reply+12,r.lease.handle);
        put32(r.reply+16,DA_UNIT); put64(r.reply+24,r.lease.physical); put32(r.reply+32,DA_BYTES);
    }
    r.allocate_rc=o->allocate(c,source,&reply,40); rc=r.allocate_rc;
    r.reply_pointer=(da_u64)(unsigned long)reply;
    if (reply) r.reply_owner=DA_PROVIDER;
    if (!rc && (!reply || reply==body)) rc=DA_BAD;
    if (rc) goto discard;
    memcpy(reply,r.reply,40); o->source(c,reply,qid);
    r.queue_rc=queue_empty(o,c,source); rc=r.queue_rc; if (rc) goto discard;
    if (s->stopped || o->interrupted(c)) { rc=DA_STOPPED; goto discard; }
    r.send_rc=o->send(c,source,reply); rc=r.send_rc; if (rc) goto discard;
    r.published=1; r.reply_owner=DA_QUEUE; s->replies++;
    if (!unit_unavailable) s->slot[r.lease.slot].published=1;
    r.request_owner=DA_PROVIDER;
    r.request_free_rc=o->release(c,qid,body); rc=r.request_free_rc;
    if (!rc) { r.request_owner=DA_FREED; s->request_frees++; }
    if (!rc && (s->stopped || o->interrupted(c))) rc=DA_STOPPED;
    goto done;
discard:
    if (reply && reply!=body) {
        r.reply_free_rc=o->release(c,source,reply);
        if (!r.reply_free_rc) { r.reply_owner=DA_FREED; s->reply_frees++; }
        else rc=r.reply_free_rc;
    }
    /* A failed reply free is retained evidence; its address/handle cannot be recycled. */
    if (new_lease && r.lease.serial && r.reply_owner!=DA_PROVIDER) {
        cleanup=release_lease(s,a,&r.lease,o,c); r.unmap_rc=cleanup;
        if (cleanup) rc=cleanup;
    }
done:
    s->pending=0;
    if (rc) return failed(s,&r,rc,1);
    s->last=r; return 0;
}
