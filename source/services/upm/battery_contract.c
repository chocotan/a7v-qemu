/* SPDX-License-Identifier: GPL-2.0-only */
/* Formal handoff from runtime/research/upm-bootstrap/battery_contract.c; history is frozen. */
#include "battery_contract.h"
#include "policy.h"

int bc_init(struct bc_state *s, unsigned level, unsigned lower, unsigned upper)
{
    if (!s || level>100 || lower>upper || upper>100) return BC_BAD;
    *s=(struct bc_state){.level=level,.lower=lower,.upper=upper,.initialized=1};
    return 0;
}
int bc_evaluate(const struct bc_state *s, const struct bc_subscription *n, bc_u32 *out)
{
    unsigned threshold;
    if (!s || !n || !out || !s->initialized || n->selector || n->bkid!=BC_BKID ||
        s->level>100 || n->lower>n->upper || n->upper>100 || n->status<1 || n->status>3)
        return BC_UNAVAILABLE;
    threshold=n->status==3 ? n->upper : n->lower;
    *out=2u+(s->level<threshold);
    return 0;
}
int bc_add(struct bc_state *s, const struct bc_actor *actor, bc_u32 selector, bc_u32 bkid)
{
    if (!s || !s->initialized || !bc_actor_matches(actor,actor)) return -EPERM;
    if (selector || bkid!=BC_BKID) return BC_UNAVAILABLE;
    if (s->sub.live) return bc_actor_matches(&s->owner,actor) ? BC_UNAVAILABLE : -EPERM;
    if (s->generation==~(bc_u64)0) return -EOVERFLOW;
    s->sub=(struct bc_subscription){.bkid=bkid,.selector=selector,.upper=s->upper,
        .lower=s->lower,.status=1,.live=1};
    s->owner=*actor;
    s->generation++;
    return 0;
}
int bc_get(const struct bc_state *s, const struct bc_actor *actor,
           bc_u32 selector, bc_u32 bkid, bc_u32 *out)
{
    if (!s || !s->initialized || !s->sub.live) return BC_UNAVAILABLE;
    if (!bc_actor_matches(&s->owner,actor)) return -EPERM;
    if (selector || bkid!=BC_BKID) return BC_UNAVAILABLE;
    return bc_evaluate(s,&s->sub,out);
}
int bc_del(struct bc_state *s, const struct bc_actor *actor, bc_u32 bkid)
{
    if (!s || !s->initialized || bkid!=BC_BKID || !s->sub.live) return BC_BAD;
    if (!bc_actor_matches(&s->owner,actor)) return -EPERM;
    if (s->in_flight || s->native_retained) return -EBUSY;
    s->sub=(struct bc_subscription){0};
    s->owner=(struct bc_actor){0};
    s->notice=(struct bc_notify){0};
    s->pending=0;
    return 0;
}
int bc_dispatch(struct bc_state *s, const struct bc_actor *actor, bc_u32 qid,
                bc_u32 source, void *body, size_t bytes, struct bc_notify *notification)
{
    bc_u32 w[4],status=0; int rc=BC_BAD;
    if (!s || !notification) return BC_BAD;
    *notification=(struct bc_notify){0};
    s->requests++; s->last_source=source; s->last_command=0;
    if (!body || bytes!=BC_BYTES || qid!=BC_QID) goto done;
    memcpy(w,body,sizeof(w)); s->last_command=w[0];
    if (source!=BC_SOURCE || !bc_actor_matches(actor,actor)) { rc=-EPERM; goto done; }
    if (w[0]!=0x920118 && w[0]!=0x920119 && w[0]!=0x920111 &&
        w[0]!=0x920112 && w[0]!=0x920113) { rc=-EOPNOTSUPP; goto done; }
    if (w[1] || w[2]!=BC_BKID) { rc=BC_UNAVAILABLE; goto done; }
    switch (w[0]) {
    case 0x920118:
        rc=w[3]==BC_SOURCE ? bc_add(s,actor,w[1],w[2]) : BC_BAD;
        break;
    case 0x920119:
        rc=w[3]==BC_SOURCE ? bc_del(s,actor,w[2]) : BC_BAD;
        break;
    case 0x920111:
    case 0x920112:
    case 0x920113:
        if (w[3]) { rc=BC_BAD; break; }
        rc=bc_get(s,actor,w[1],w[2],&status);
        if (rc) break;
        w[3]=status;
        if (w[0]==0x920111) { s->gets++; break; }
        if (s->in_flight) { rc=-EBUSY; break; }
        if (s->pending && s->notice.words[0]!=w[0]) { rc=-EBUSY; break; }
        if (s->attempts==~(bc_u64)0) { rc=-EOVERFLOW; break; }
        if (!s->pending && status!=s->sub.status) {
            s->sub.status=status;
            s->notice=(struct bc_notify){.present=1,.qid=BC_QID,.source=BC_SOURCE};
            memcpy(s->notice.words,w,sizeof(w)); s->pending=1;
        }
        if (s->pending) {
            s->in_flight=1; s->notice.token=++s->attempts;
            *notification=s->notice;
        }
        break;
    default:
        /* Wire UPDATE 920114 still targets 4224 in Sony; this slice rejects it. */
        rc=-EOPNOTSUPP;
        break;
    }
    memcpy(body,w,sizeof(w));
done:
    if (body && bytes>=8) { bc_u32 error=(bc_u32)rc; memcpy((char *)body+4,&error,4); }
    s->last_error=rc;
    if (rc) s->rejected++;
    return rc;
}
int bc_change_level(struct bc_state *s, const struct bc_actor *actor, unsigned level)
{
    if (!s || !s->initialized || level>100) return BC_BAD;
    if (!s->sub.live || !bc_actor_matches(&s->owner,actor)) return -EPERM;
    if (s->pending || s->in_flight || s->native_retained) return -EBUSY;
    s->level=level;
    return 0;
}
int bc_notify_finish(struct bc_state *s, const struct bc_actor *actor,
                     bc_u64 token, int result, int native_retained)
{
    if (!s || !s->pending || !s->in_flight || !bc_actor_matches(&s->owner,actor) ||
        s->notice.token!=token) return -ESTALE;
    if (!result && native_retained) return -EINVAL;
    s->in_flight=0; s->native_retained=!!native_retained; s->last_error=result;
    if (result) { s->rejected++; return result; }
    s->delivered++; s->pending=0; s->notice=(struct bc_notify){0};
    return 0;
}
