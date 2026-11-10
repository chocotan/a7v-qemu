/* SPDX-License-Identifier: GPL-2.0-only */
#include "mp_state.h"
#ifdef __KERNEL__
#include <linux/sched.h>
#else
#include <unistd.h>
#endif

static cp_u32 current_tgid(void)
{
#ifdef __KERNEL__
    return (cp_u32)current->tgid;
#else
    return (cp_u32)getpid();
#endif
}
static cp_u32 word(const void *p) { cp_u32 v; memcpy(&v, p, 4); return v; }
int cp_selector_parameters_valid(const char *p)
{ return p && (!strcmp(p, CP_SELECTOR_DISABLED) || !strcmp(p, CP_SELECTOR_PROFILE)); }
int cp_selector_routed(const struct cp_state *s, cp_u32 qid)
{ return s && s->selector.enabled && qid == CP_SELECTOR_QID; }
static int state_read(const struct cp_state *s)
{
    const struct cp_selector_state *m = &s->selector;
    const struct cp_release_state *r = &s->release;
    const struct cp_mp_state *mp = s->mp;
    unsigned i;
    if (m->owner != s || m->resource != (cp_u64)(unsigned long)m ||
        m->origin != CP_SELECTOR_ORIGIN ||
        m->enabled != 1 || m->initialized != 1 ||
        !s->instance_generation || m->instance_generation != s->instance_generation ||
        !s->lease.generation || m->lease_generation != s->lease.generation ||
        s->lease.bytes != CP_TABLE_BYTES || r->owner != s || r->enabled != 1 || r->initialized != 1 ||
        r->lease_generation != s->lease.generation || r->instance_generation != s->instance_generation ||
        r->logical != s->lease.logical || r->physical != s->lease.physical || r->bytes != s->lease.bytes ||
        !mp || mp->parent != s || mp->enabled != 1 || memcmp(&mp->lease, &s->lease, sizeof(s->lease)) ||
        m->initial_writes != CP_SELECTOR_SLOTS || m->initial_readbacks != CP_SELECTOR_SLOTS ||
        m->tail_pending > 1 || m->event_sent || m->resource_completed) return CP_BAD;
    for (i = 0; i < CP_SELECTOR_SLOTS; i++) {
        const struct cp_selector_slot *x = &m->slot[i];
        unsigned char flag;
        cp_u32 token;
        /* Unknown original flag/token prestates stay fail-closed, never zero-guessed. */
        if (x->flag_known != 1 || x->token_known > 1 || x->revision == (cp_u64)-1) return CP_BAD;
        flag = x->flag;
        token = x->token;
        if (flag || flag != x->flag || token != x->token) return CP_BAD;
    }
    return 0;
}
int cp_selector_create(struct cp_state *s, const char *profile)
{
    static const struct cp_selector_state fresh;
    struct cp_selector_state *m;
    struct cp_release_state expected;
    unsigned i;
    if (!s || !cp_selector_parameters_valid(profile) || s->phase != CP_BOUND ||
        !s->lease.generation || s->lease.bytes != CP_TABLE_BYTES || s->owner_bound ||
        s->requests || s->pending || s->quarantined || s->lease_published ||
        memcmp(&s->selector, &fresh, sizeof(fresh))) return CP_BAD;
    if (!strcmp(profile, CP_SELECTOR_DISABLED)) return 0;
    if (!s->mp || s->mp->enabled != 1 || s->mp->bound || s->mp->pending || s->mp->quarantined ||
        s->mp->parent != s || memcmp(&s->mp->lease, &s->lease, sizeof(s->lease)) ||
        !s->audio.enabled || !s->display_enabled || !s->imaging.enabled ||
        !s->audio.identity.instance || s->mp->identity.instance != s->audio.identity.instance ||
        s->mp->identity.generation != s->lease.generation) return CP_BAD;
    memset(&expected, 0, sizeof(expected));
    expected.owner = s; expected.lease_generation = s->lease.generation;
    expected.instance_generation = s->instance_generation;
    expected.logical = s->lease.logical; expected.physical = s->lease.physical; expected.bytes = s->lease.bytes;
    expected.enabled = expected.initialized = expected.requested_known = expected.suppressed_known = 1;
    expected.deferred_known = expected.cookie_tag_known = 1; expected.cookie_tag = 0xffffffffu;
    expected.initial_writes = expected.initial_readbacks = 1;
    expected.notification_slots_known = 0x7fffu;
    expected.notification_slot_writes = expected.notification_slot_readbacks = 15;
    expected.reset_controls_known = 0x3fu;
    expected.reset_initial_writes = expected.reset_initial_readbacks = 6;
    if (memcmp(&s->release, &expected, sizeof(expected))) return CP_BAD;
    m = &s->selector;
    m->owner = s; m->lease_generation = s->lease.generation;
    m->instance_generation = s->instance_generation; m->resource = (cp_u64)(unsigned long)m;
    m->origin = CP_SELECTOR_ORIGIN;
    m->enabled = m->initialized = 1;
    /* Explicit new functional resource initial values; no Sony slot initialization claim. */
    for (i = 0; i < CP_SELECTOR_SLOTS; i++) {
        m->slot[i].flag = 0;
        m->slot[i].token = 0;
        m->slot[i].flag_known = 1;
        m->slot[i].token_known = 0;
        m->slot[i].revision = 0;
        if (m->slot[i].flag != 0 || m->slot[i].token != 0) {
            *m = fresh;
            return CP_BAD;
        }
    }
    m->initial_writes = CP_SELECTOR_SLOTS;
    m->initial_readbacks = CP_SELECTOR_SLOTS;
    if (state_read(s)) { *m = fresh; return CP_BAD; }
    return 0;
}
static int aliases(const struct cp_state *s, const void *p, unsigned bytes)
{
    unsigned long x = (unsigned long)p, y = (unsigned long)s;
    unsigned long z = (unsigned long)s->mp;
    return x > (unsigned long)-1 - bytes || y > (unsigned long)-1 - sizeof(*s) ||
        (x <= y ? y - x < bytes : x - y < sizeof(*s)) ||
        (s->mp && (z > (unsigned long)-1 - sizeof(*s->mp) ||
        (x <= z ? z - x < bytes : x - z < sizeof(*s->mp))));
}
static int guard(const struct cp_state *s, const struct cp_actor *a)
{
    if (!cp_actor_equal(a, a) || a->tgid != current_tgid() || !s->owner_bound ||
        !cp_actor_equal(a, &s->owner) || s->phase != CP_ENABLED || !s->lease_published ||
        s->producers || s->borrowers || state_read(s) ||
        s->mp->pending || s->mp->quarantined) return CP_BAD;
    /* The AP can program a selector before registering the MP models; cp_release_inventory_guard
     * still performs the two real CAP-table passes in that window. */
    if (s->mp->bound && (!cp_actor_equal(a, &s->mp->actor) ||
        s->mp->identity.actor != a->leader_cookie)) return CP_BAD;
    return 0;
}
static int verify(const struct cp_state *s, const struct cp_selector_state *expected)
{
    struct cp_selector_state actual = s->selector;
    unsigned i;
    for (i = 0; i < CP_SELECTOR_SLOTS; i++) {
        actual.slot[i].flag = s->selector.slot[i].flag;
        actual.slot[i].token = s->selector.slot[i].token;
    }
    return state_read(s) || memcmp(&actual, expected, sizeof(actual)) ? CP_BAD : 0;
}
static int interrupted(struct cp_state *s, const struct cp_ops *o, void *c, struct cp_record *r)
{
    r->release_interrupt_rc = o->interrupted(c);
    return r->release_interrupt_rc < 0 ? r->release_interrupt_rc :
        r->release_interrupt_rc || s->quarantined || (s->mp && (s->mp->pending || s->mp->quarantined)) ?
        CP_QUARANTINED : 0;
}
static int checkpoint(struct cp_state *s, const struct cp_actor *a, const struct cp_ops *o,
                      void *c, struct cp_record *r, void *body, const struct cp_selector_state *expected)
{
    cp_u32 source = 0;
    int bytes = 0, rc = interrupted(s, o, c, r);
    if (!rc) {
        rc = r->release_metadata_rc = o->message_info(c, body, &source, &bytes);
        if (!rc && (source != CP_SELECTOR_SOURCE || bytes != 16)) rc = r->release_metadata_rc = CP_BAD;
    }
    if (!rc) rc = interrupted(s, o, c, r);
    if (!rc && (!cp_actor_equal(a, &r->actor) || guard(s, a) || memcmp(body, r->raw, 16))) rc = CP_BAD;
    if (!rc) rc = r->readback_rc = verify(s, expected);
    return rc;
}
int cp_selector_dispatch(struct cp_state *s, const struct cp_actor *a, int sync, cp_u32 qid,
                         cp_u32 source, void *body, int bytes, const struct cp_ops *o, void *c)
{
    static const unsigned char head[4] = {5, 0, 0x37, 0x40};
    struct cp_selector_state before, expected;
    struct cp_record r;
    struct cp_selector_slot *slot;
    cp_u64 previous;
    unsigned index;
    int rc;
    if (!cp_selector_routed(s, qid)) return CP_BAD;
    previous = s->requests;
    cp_record_start(s, &r, a, sync, qid, source, body, bytes);
    if (s->quarantined) return cp_record_fail(s, &r, CP_QUARANTINED);
    if (s->pending) return cp_record_fail(s, &r, CP_BUSY);
    if (sync) {
        if (s->synchronous_rejected != (cp_u64)-1) s->synchronous_rejected++;
        return cp_record_fail(s, &r, CP_BAD);
    }
    if (!o || !o->read || !o->write || !o->publish || !o->queue || !o->allocate ||
        !o->source || !o->send || !o->release || !o->interrupted || !o->message_info || !o->dmm_identity ||
        !body || bytes != 16 || source != CP_SELECTOR_SOURCE || aliases(s, body, 16) || guard(s, a) ||
        memcmp(r.raw, head, 4) || word(r.raw + 12) != 0xffffffffu ||
        previous == (cp_u64)-1 || s->request_frees == (cp_u64)-1 ||
        s->selector.accepted == (cp_u64)-1 || s->selector.readbacks > (cp_u64)-1 - 2)
        return cp_record_fail(s, &r, CP_BAD);
    /* The original helper indexes an unchecked 26-slot array; the scanner only covers 0..25. */
    index = r.raw[8];
    if (index >= CP_SELECTOR_SLOTS) return cp_record_fail(s, &r, CP_BAD);
    slot = &s->selector.slot[index];
    if (slot->flag_known != 1 || slot->flag != 0 || slot->token_known > 1 ||
        slot->revision == (cp_u64)-1) return cp_record_fail(s, &r, CP_BAD);
    before = s->selector; expected = before; s->pending = 1;
    r.release_cookie = word(r.raw + 4);
    rc = checkpoint(s, a, o, c, &r, body, &before);
    if (!rc) rc = r.release_inventory_rc = cp_release_inventory_guard(s, a, o, c);
    if (!rc) rc = checkpoint(s, a, o, c, &r, body, &before);
    if (rc) goto finish;
    /* Old local flag zero short-circuits the conditional event; original global enable is unknown. */
    if (slot->flag != 0) { rc = CP_BAD; goto finish; }
    slot->flag = 0;
    slot->token = word(r.raw + 4);
    slot->token_known = 1;
    slot->revision++;
    s->selector.tail_pending = 1; s->selector.event_sent = s->selector.resource_completed = 0;
    s->selector.readbacks += 2;
    s->selector.last_index = index;
    expected.slot[index].flag = 0;
    expected.slot[index].token = word(r.raw + 4);
    expected.slot[index].token_known = 1;
    expected.slot[index].revision++;
    expected.tail_pending = 1; expected.readbacks += 2; expected.last_index = index;
    r.setter_rc = 0;
    rc = r.readback_rc = verify(s, &expected);
    if (!rc) rc = r.readback_rc = verify(s, &expected);
    if (!rc) rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (!rc) rc = r.release_inventory_rc = cp_release_inventory_guard(s, a, o, c);
    if (!rc) rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (rc) goto finish;
    r.request_owner = CP_OWNER_PROVIDER;
    rc = r.request_free_rc = o->release(c, qid, body);
    if (!rc) { r.request_owner = CP_OWNER_FREED; s->request_frees++; }
    else r.request_owner = CP_OWNER_UNCERTAIN;
    if (!rc) rc = interrupted(s, o, c, &r);
    if (!rc && (!cp_actor_equal(a, &r.actor) || guard(s, a))) rc = CP_BAD;
    if (!rc) rc = r.readback_rc = verify(s, &expected);
    if (!rc) s->selector.accepted++;
finish:
    if (rc) {
        s->selector = before;
        r.rollback_rc = verify(s, &before);
        if (!r.rollback_rc) r.rollback_rc = verify(s, &before);
        if (r.rollback_rc) { r.control_uncertain = 1; rc = r.rollback_rc; }
        if (r.request_owner == CP_OWNER_UNCERTAIN || r.request_owner == CP_OWNER_FREED) r.control_uncertain = 1;
    }
    s->pending = 0;
    if (rc) return cp_record_fail(s, &r, rc);
    s->last = r;
    return 0;
}
