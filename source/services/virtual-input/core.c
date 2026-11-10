/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"
#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <string.h>
#endif
_Static_assert(sizeof(struct vp_edge)==16,"producer16");
_Static_assert(sizeof(struct vp_phy)==20,"phy20");
_Static_assert(sizeof(struct vp_status)==24,"status24");
_Static_assert(offsetof(struct vp_status,phy.status)==12,"original getter result");
#define KEY_CODE(name,code) code,
static const vp_u32 key_codes[]={VP_KEY_ROWS(KEY_CODE)};
#undef KEY_CODE
static int valid_actor(const struct vp_actor *a)
{
    return a && a->tgid && a->start_ns && a->boot_ns && a->leader && a->mm;
}
int vp_actor_equal(const struct vp_actor *a,const struct vp_actor *b)
{
    return valid_actor(a) && valid_actor(b) && a->tgid==b->tgid && a->start_ns==b->start_ns &&
        a->boot_ns==b->boot_ns && a->exec_id==b->exec_id && a->leader==b->leader && a->mm==b->mm;
}
int vp_qid_valid(vp_u32 qid)
{
    /* Original local queues share low16, including across different high tags. */
    return (qid>>28)==8 && (qid&0x7fffu) && !(qid&0x8000u) &&
        (qid&0xffffu)!=(VP_RECV_QID&0xffffu) && qid!=VP_GETTER_SOURCE;
}
int vp_receiver_shape_valid(vp_u32 queued,vp_u32 waiters,vp_u32 broadcast,vp_u32 sync)
{
    /* Native osal_stat_msgq word1 also counts the original rcv_msg_tmo waiter. */
    return waiters<=1 && !broadcast && !sync && !(queued && waiters);
}
static int live(const struct vp_state *s)
{
    return s && s->self==(unsigned long)s && s->generation;
}
static int writer(const struct vp_state *s,const struct vp_actor *a,vp_u64 lease)
{
    return live(s) && s->opened && lease && lease==s->lease && vp_actor_equal(a,&s->writer);
}
static int position(vp_u32 key)
{
    unsigned i;
    for (i=0;i<VP_KEY_COUNT;i++) if (key_codes[i]==key) return (int)i;
    return -1;
}
int vp_init(struct vp_state *s,vp_u32 qid)
{
    unsigned i;
    if (!s || !vp_qid_valid(qid)) return -EINVAL;
    if (s->self) return -EBUSY;
    memset(s,0,sizeof(*s)); s->self=(unsigned long)s; s->qid=qid; s->generation=1;
    for (i=0;i<VP_KEY_COUNT;i++) {
        s->keys[i].key_code=key_codes[i]; s->keys[i].from_type=1;
    }
    return 0;
}
int vp_attach(struct vp_state *s,unsigned long registration)
{
    if (!live(s) || !registration) return -EINVAL;
    if (s->registration) return -EBUSY;
    s->registration=registration;
    return 0;
}
int vp_bind_reader(struct vp_state *s,const struct vp_actor *a)
{
    if (!live(s) || !s->registration) return -ENODEV;
    if (!valid_actor(a)) return -EINVAL;
    if (s->reader.tgid) return vp_actor_equal(a,&s->reader) ? 0 : -EPERM;
    s->reader=*a;
    return 0;
}
int vp_open(struct vp_state *s,const struct vp_actor *a)
{
    if (!live(s) || !s->registration) return -ENODEV;
    if (!valid_actor(a)) return -EINVAL;
    if (s->opened) return -EBUSY;
    if (s->writer.tgid && !vp_actor_equal(a,&s->writer)) return -EPERM;
    s->writer=*a; s->opened=1;
    return 0;
}
int vp_close(struct vp_state *s,const struct vp_actor *a)
{
    if (!live(s) || !s->opened || !vp_actor_equal(a,&s->writer)) return -EPERM;
    if (s->pending) return -EBUSY;
    s->opened=0; s->active=0;
    /* Held states and ownership survive close; never synthesize a release. */
    return 0;
}
int vp_activate(struct vp_state *s,const struct vp_actor *a,vp_u64 lease,vp_u32 flags)
{
    if (!live(s) || !s->opened || !vp_actor_equal(a,&s->writer)) return -EPERM;
    if (!lease || flags!=VP_MAIN_RECV_READY) return -EINVAL;
    if (!s->registration || !s->reader.tgid) return -ENODEV;
    if (s->uncertain || s->retained) return -EUCLEAN;
    if (s->pending || s->active) return -EBUSY;
    if (s->lease && s->lease!=lease) return -ESTALE;
    s->lease=lease; s->active=1;
    return 0;
}
int vp_prepare(struct vp_state *s,const struct vp_actor *a,vp_u64 lease,
               const struct vp_edge *edge,vp_u64 *token)
{
    int p;
    if (!writer(s,a,lease)) return -EPERM;
    if (!edge || !token) return -EINVAL;
    if (!s->registration || !s->active || !s->reader.tgid) return -ENODEV;
    if (s->uncertain || s->retained) return -EUCLEAN;
    if (s->pending) return -EBUSY;
    p=position(edge->key_code);
    if (p<0) return -ENOENT;
    if (edge->sub_key_code || edge->ex_info || edge->status<0 || edge->status>1) return -EOPNOTSUPP;
    if (edge->status==s->keys[p].status) return -EALREADY;
    if (s->event_serial==~(vp_u64)0 || s->generation==~(vp_u64)0 ||
        s->attempt_serial==~(vp_u64)0) return -EOVERFLOW;
    s->candidate=*edge; s->token=++s->attempt_serial; s->pending=1;
    *token=s->token;
    return 0;
}
static int query_boundary(const struct vp_state *s,const struct vp_actor *a,vp_u32 qid,
                          vp_u32 source,const void *body,size_t bytes)
{
    if (!live(s) || !s->registration) return -ENODEV;
    if (qid!=s->qid || source!=VP_GETTER_SOURCE || !vp_actor_equal(a,&s->reader)) return -EPERM;
    if (!body || bytes!=sizeof(struct vp_status)) return -EMSGSIZE;
    return 0;
}
int vp_query(struct vp_state *s,const struct vp_actor *a,vp_u32 qid,vp_u32 source,
             void *body,size_t bytes)
{
    struct vp_status request,reply;
    int p,rc=query_boundary(s,a,qid,source,body,bytes);
    if (rc) return rc;
    memcpy(&request,body,sizeof(request));
    if (request.opcode) return -EOPNOTSUPP;
    if (s->uncertain || s->retained) return -EUCLEAN;
    if (s->pending) return -EAGAIN;
    p=position(request.phy.key_code);
    if (p<0) return -ENOENT;
    reply.opcode=0; reply.phy=s->keys[p];
    memcpy(body,&reply,sizeof(reply));
    return 0;
}
int vp_sync_reply(struct vp_state *s,const struct vp_actor *a,vp_u32 qid,vp_u32 source,
                  void *body,size_t bytes)
{
    struct vp_status reply;
    int boundary=query_boundary(s,a,qid,source,body,bytes),rc=boundary;
    if (!live(s)) return rc;
    if (!boundary) {
        rc=vp_query(s,a,qid,source,body,bytes);
        if (rc) {
            memcpy(&reply,body,sizeof(reply));
            /* The original getter returns this status word as its business result. */
            reply.phy.status=VP_STATUS_UNKNOWN;
            memcpy(body,&reply,sizeof(reply)); s->status_unknown++;
        } else s->status_ok++;
    } else s->status_rejected++;
    s->last_status_error=rc; s->last_status_source=source; s->last_status_tgid=a ? a->tgid:0;
    s->last_status_bytes=bytes>0xffffffffu ? 0xffffffffu : (vp_u32)bytes;
    return rc; /* Ledger only: the native void callback never treats this as transport rc. */
}
int vp_readback(const struct vp_state *s,const struct vp_actor *a,struct vp_snapshot *out)
{
    if (!live(s) || !s->opened || !vp_actor_equal(a,&s->writer)) return -EPERM;
    if (!out) return -EINVAL;
    memset(out,0,sizeof(*out));
    out->lease=s->lease; out->generation=s->generation; out->event_serial=s->event_serial;
    out->attempts=s->attempt_serial; out->qid=s->qid; out->count=VP_KEY_COUNT;
    out->opened=s->opened; out->active=s->active; out->pending=s->pending;
    out->uncertain=s->uncertain; out->retained=s->retained!=NULL; out->reader_bound=s->reader.tgid!=0;
    memcpy(out->keys,s->keys,sizeof(s->keys));
    out->status_ok=s->status_ok; out->status_unknown=s->status_unknown; out->status_rejected=s->status_rejected;
    out->last_status_error=s->last_status_error; out->last_status_source=s->last_status_source;
    out->last_status_bytes=s->last_status_bytes; out->last_status_tgid=s->last_status_tgid;
    return 0;
}
struct vp_result vp_deliver(const struct vp_state *s,const struct vp_actor *actor,
                             vp_u64 lease,vp_u64 token,const struct vp_transport *ops,void *context)
{
    struct vp_result result={VP_NOT_ENQUEUED,-EINVAL,0,NULL};
    struct vp_edge edge;
    vp_u32 source;
    void *body=NULL;
    if (!writer(s,actor,lease) || !s->active || !s->registration || !s->pending || s->token!=token ||
        s->uncertain || s->retained) return result;
    edge=s->candidate; source=s->qid;
    if (!ops || !ops->receiver_live || !ops->allocate || !ops->set_source || !ops->send || !ops->release)
        return result;
    result.send_rc=ops->receiver_live(context);
    if (result.send_rc) return result;
    result.send_rc=ops->allocate(context,VP_RECV_QID,&body,sizeof(edge));
    if (result.send_rc) {
        if (body) { result.outcome=VP_SEND_UNCERTAIN; result.retained=body; }
        return result;
    }
    if (!body) { result.outcome=VP_SEND_UNCERTAIN; result.send_rc=-EIO; return result; }
    memcpy(body,&edge,sizeof(edge)); ops->set_source(context,body,source);
    result.send_rc=ops->receiver_live(context);
    if (!result.send_rc) result.outcome=ops->send(context,VP_RECV_QID,body,&result.send_rc);
    if (result.outcome==VP_ENQUEUED && !result.send_rc) {
        result.send_rc=ops->receiver_live(context);
        if (result.send_rc) result.outcome=VP_SEND_UNCERTAIN;
        return result; /* Receiver may already have freed body. */
    }
    if (result.outcome!=VP_NOT_ENQUEUED || !result.send_rc) {
        result.outcome=VP_SEND_UNCERTAIN;
        if (!result.send_rc) result.send_rc=-EIO;
        return result;
    }
    result.free_rc=ops->release(context,VP_RECV_QID,body);
    if (result.free_rc) result.retained=body;
    return result;
}
int vp_finish(struct vp_state *s,const struct vp_actor *a,vp_u64 lease,vp_u64 token,
              struct vp_result result)
{
    int p;
    if (!writer(s,a,lease)) return -EPERM;
    if (!s->pending || token!=s->token) return -ESTALE;
    s->pending=0; s->retained=result.retained;
    if (result.outcome==VP_ENQUEUED && !result.send_rc && !result.free_rc && !result.retained) {
        p=position(s->candidate.key_code);
        if (p<0) { s->uncertain=1; return -EUCLEAN; }
        s->keys[p].status=s->candidate.status; s->generation++; s->event_serial++;
        return 0;
    }
    if (result.outcome!=VP_NOT_ENQUEUED || !result.send_rc || result.free_rc || result.retained) {
        s->uncertain=1; return -EUCLEAN;
    }
    return result.send_rc;
}
