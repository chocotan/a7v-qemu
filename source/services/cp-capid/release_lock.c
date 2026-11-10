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
int cp_release_parameters_valid(const char *p)
{ return p && (!strcmp(p, CP_RELEASE_DISABLED) || !strcmp(p, CP_RELEASE_PROFILE)); }
int cp_release_routed(const struct cp_state *s, cp_u32 qid)
{ return s && s->release.enabled && qid == CP_RELEASE_QID; }
static int mp_identity(const struct cp_state *s)
{
    const struct cp_mp_state *m = s->mp;
    return m && m->enabled == 1 && m->parent == s &&
        !memcmp(&m->lease, &s->lease, sizeof(m->lease)) &&
        s->audio.enabled && s->display_enabled &&
        m->identity.instance == s->audio.identity.instance && m->identity.instance &&
        m->identity.generation == s->lease.generation ? 0 : CP_BAD;
}
static int state_read(const struct cp_state *s)
{
    const struct cp_release_state *m = &s->release;
    cp_u32 requested, suppressed, effective, deferred, cookie;
    if (m->owner != s || m->enabled != 1 || m->initialized != 1 ||
        !s->lease.generation || m->lease_generation != s->lease.generation ||
        m->instance_generation != s->instance_generation || m->logical != s->lease.logical ||
        m->physical != s->lease.physical || m->bytes != s->lease.bytes ||
        m->bytes != CP_TABLE_BYTES || m->requested_known != 1 || m->suppressed_known != 1 ||
        m->deferred_known != 1 || m->cookie_tag_known != 1 || m->resource_completed ||
        m->hold_known || m->other_known || m->arbiter_pending > 1 || m->maintenance_pending > 1)
        return CP_BAD;
    requested = m->requested; suppressed = m->suppressed; effective = m->effective;
    deferred = m->deferred_outstanding; cookie = m->cookie_tag;
    return requested == m->requested && suppressed == m->suppressed &&
        effective == m->effective && effective == (requested & ~suppressed) &&
        !deferred && deferred == m->deferred_outstanding && cookie == 0xffffffffu &&
        cookie == m->cookie_tag ? 0 : CP_BAD;
}
int cp_release_create(struct cp_state *s, const char *profile)
{
    static const struct cp_release_state fresh;
    struct cp_release_state *m;
    unsigned i;
    if (!s || !cp_release_parameters_valid(profile) || s->phase != CP_BOUND ||
        !s->lease.generation || s->lease.bytes != CP_TABLE_BYTES || s->owner_bound ||
        s->requests || s->pending || s->quarantined || s->lease_published ||
        memcmp(&s->release, &fresh, sizeof(fresh))) return CP_BAD;
    if (!strcmp(profile, CP_RELEASE_DISABLED)) return 0;
    if (mp_identity(s) || s->mp->bound || s->mp->pending || s->mp->quarantined) return CP_BAD;
    m = &s->release;
    m->owner = s; m->lease_generation = s->lease.generation;
    m->instance_generation = s->instance_generation;
    m->logical = s->lease.logical; m->physical = s->lease.physical; m->bytes = s->lease.bytes;
    m->enabled = m->initialized = m->requested_known = m->suppressed_known = 1;
    m->deferred_known = m->cookie_tag_known = 1;
    /* Explicit new virtual manager: no downstream job has been started by this source. */
    m->requested = 0; m->suppressed = 0; m->effective = 0;
    m->deferred_outstanding = 0; m->cookie_tag = 0xffffffffu; m->initial_writes = 1;
    if (state_read(s)) { *m = fresh; return CP_BAD; }
    m->initial_readbacks = 1;
    /* Explicit virtual slots start inactive; this profile admits no activation command.
     * These are not inferred Sony slots or the unrelated26-entry4037 inventory. */
    for (i=0;i<15;i++) {
        m->notification_slots_active[i]=0;
        m->notification_slot_writes++;
        if (m->notification_slots_active[i]) { *m=fresh; return CP_BAD; }
        m->notification_slot_readbacks++;
        m->notification_slots_known|=1u<<i;
    }
    for (i=0;i<6;i++) {
        m->reset_controls[i]=0; m->reset_initial_writes++;
        if (m->reset_controls[i]) { *m=fresh; return CP_BAD; }
        m->reset_initial_readbacks++; m->reset_controls_known|=1u<<i;
    }
    return 0;
}
static int overlaps(const void *a, size_t an, const void *b, size_t bn)
{
    unsigned long x = (unsigned long)a, y = (unsigned long)b;
    return x > (unsigned long)-1 - an || y > (unsigned long)-1 - bn ||
           (x <= y ? y - x < an : x - y < bn);
}
static int aliases(const struct cp_state *s, const void *p, unsigned bytes)
{
    return overlaps(p, bytes, s, sizeof(*s)) ||
        (s->mp && overlaps(p, bytes, s->mp, sizeof(*s->mp)));
}
/* Same conditions as guard(), reported as a distinct reason so a refusal is attributable. */
static int release_guard_why(const struct cp_state *s,const struct cp_actor *a)
{
    const struct cp_mp_state *m = s->mp;
    if (!s->owner_bound) return 1;
    if (!cp_actor_equal(a,&s->owner)) return 2;
    if (s->phase != CP_ENABLED) return 3;
    if (!s->lease_published) return 4;
    if (s->producers || s->borrowers) return 5;
    if (mp_identity(s)) return 6;
    /* The AP can release before the MP model finishes binding; the release only sets the
     * requested bit and every later checkpoint still enforces full state equality, so an
     * unbound MP is tolerated here while pending/quarantined are not. */
    if (m->pending || m->quarantined) return 7;
    return 0;
}
static int guard(const struct cp_state *s, const struct cp_actor *a)
{
    const struct cp_mp_state *m = s->mp;
    unsigned i;
    if (!cp_actor_equal(a, a) || a->tgid != current_tgid() ||
        !s->owner_bound || !cp_actor_equal(a, &s->owner) || s->phase != CP_ENABLED ||
        !s->lease_published || s->producers || s->borrowers || mp_identity(s)) return CP_BAD;
    /* Until the AP registers the MP models there is no registry to cross-check; the CAP
     * table read is the whole evidence in that window (see cp_release_inventory_guard). */
    if (!m->bound) return state_read(s);
    if (m->pending || m->quarantined || !cp_actor_equal(a, &m->actor) ||
        m->identity.actor != a->leader_cookie ||
        !mps_identity_equal(&m->no_frame.identity, &m->identity) ||
        m->no_frame.resource != (cp_u64)(unsigned long)&m->no_frame ||
        m->no_frame.revision != m->registry.slots[7].revision ||
        m->no_frame.available_frames || m->no_frame.held_buffers ||
        !mps_identity_equal(&m->registry.identity, &m->identity) ||
        m->registry.profile != MPS_VIRTUAL_UI_SPARSE ||
        m->control.pending_actions || m->control.reserved) return CP_BAD;
    for (i = 0; i < MPS_PRIMARY_SLOTS; ++i)
        if (i != 7 && i != 10 && i != 11 && i != 12 &&
            (m->registry.slots[i].presence != (mps_payload_size(i) ? MPS_SLOT_UNREGISTERED : MPS_SLOT_ABSENT) ||
             m->registry.slots[i].bytes)) return CP_BAD;
    return state_read(s);
}
static int registry_read(void *c, struct mps_registry *out)
{ memcpy(out, &((struct cp_mp_state *)c)->registry, sizeof(*out)); return 0; }
static int inventory(struct cp_state *s, const struct cp_actor *a, const struct cp_ops *o, void *c)
{
    static const cp_u32 header[5] = {1024, 1023, 1023, 1023, 0};
    unsigned char chunk[256];
    struct cp_mp_state *m = s->mp;
    struct cp_release_state *r = &s->release;
    struct mpc_control control, again;
    struct cp_hdmi_values hdmi;
    struct da_identity audio;
    struct mps_reader reader = {registry_read, m};
    struct mps_stop stop;
    unsigned pass, i;
    cp_u64 at;
    int rc = guard(s, a);
    if (rc) return rc;
    if (m->pending || m->quarantined ||
        r->inventory_checks == (cp_u64)-1 || r->inventory_unbound == (cp_u64)-1 ||
        r->no_frame_reads > (cp_u64)-1 - 2 ||
        r->table_bytes_checked > (cp_u64)-1 - 0x8000u) return CP_BAD;
    rc = cp_hdmi_readback(s, &hdmi);
    if (!rc) rc = o->dmm_identity(c, &audio);
    if (!rc && memcmp(&audio, &s->audio.identity, sizeof(audio))) rc = CP_BAD;
    if (rc) return rc;
    /* The AP may release before it registers the MP models; before bind there is no registry,
       so only the two real CAP-table passes below are evidence and the counters say so. */
    if (m->bound && (!cp_actor_equal(a, &m->actor) ||
        m->identity.actor != a->leader_cookie ||
        m->control_owner.instance != m->identity.instance ||
        m->control_owner.generation != m->identity.generation ||
        m->control_owner.actor != m->identity.actor)) return CP_BAD;
    if (m->bound) {
        rc = mpc_readback(&m->control, &m->control_owner, &control);
        if (!rc) rc = mpc_readback(&m->control, &m->control_owner, &again);
        if (!rc && (memcmp(&control, &again, sizeof(control)) ||
            control.pending_actions || control.reserved)) rc = CP_BAD;
        if (!rc) rc = mps_read_twice(&m->identity, &reader, &m->work, &stop);
        if (!rc && (m->work.first.profile != MPS_VIRTUAL_UI_SPARSE ||
            m->work.first.control_state != control.current_state ||
            m->work.first.fullsync_flag > 1 ||
            (!m->work.first.fullsync_flag && control.current_state != MPC_INIT))) rc = CP_BAD;
        /* A real784B update can bind the sparse registry before the first fullsync. */
        if (rc) return rc;
        for (i = 0; i < MPS_PRIMARY_SLOTS; ++i) {
            struct mps_value *v = &m->work.first.slots[i];
            if (i == 7 || i == 10 || i == 11 || i == 12) {
                rc = mps_readback(&m->registry, &m->identity, i, &m->work.second.slots[i]);
                if (rc || memcmp(v, &m->work.second.slots[i], sizeof(*v))) return CP_BAD;
            } else if (v->presence != (mps_payload_size(i) ? MPS_SLOT_UNREGISTERED : MPS_SLOT_ABSENT) || v->bytes)
                return CP_BAD;
        }
        r->no_frame_reads++;
        rc = mps_no_frame_read(&m->no_frame, 7, &m->model_work.first);
        if (!rc) {
            r->no_frame_reads++;
            rc = mps_no_frame_read(&m->no_frame, 7, &m->model_work.second);
        }
        if (!rc) {
            const struct mps_model_source *f = &m->model_work.first;
            const struct mps_value *v = &m->work.first.slots[7];
            if (memcmp(f, &m->model_work.second, sizeof(*f)) ||
                !mps_identity_equal(&f->identity, &m->identity) || f->model != 7 || f->bytes != 8 ||
                f->known[0] != 0xff || v->origin != MPS_FUNCTIONAL_SOURCE ||
                v->resource != f->resource || v->revision != f->revision ||
                memcmp(v->payload, f->payload, 8) || m->no_frame.available_frames || m->no_frame.held_buffers)
                rc = CP_BAD;
        }
        if (rc) return rc;
    }
    /* Two complete real passes; empty CAP records alone never prove release-slot idle. */
    for (pass = 0; pass < 2; ++pass) {
        rc = o->read(c, 0, chunk, sizeof(header));
        if (rc) return rc;
        if (memcmp(chunk, header, sizeof(header))) return CP_BAD;
        for (at = sizeof(header); at < CP_TABLE_BYTES; at += sizeof(chunk)) {
            rc = o->read(c, at, chunk, sizeof(chunk));
            if (rc) return rc;
            r->table_bytes_checked += sizeof(chunk);
            for (i = 0; i < sizeof(chunk); ++i) if (chunk[i]) return CP_BAD;
        }
    }
    rc = guard(s, a);
    if (!rc) { if (m->bound) r->inventory_checks++; else r->inventory_unbound++; }
    return rc;
}
int cp_release_inventory_guard(struct cp_state *s, const struct cp_actor *a,
                               const struct cp_ops *o, void *c)
{
    if (!s || s->release.enabled != 1 || s->release.initialized != 1 ||
        !o || !o->read || !o->write || !o->publish || !o->queue || !o->allocate ||
        !o->source || !o->send || !o->release || !o->interrupted ||
        !o->message_info || !o->dmm_identity) return CP_BAD;
    {
        cp_u64 total = s->release.inventory_checks + s->release.inventory_unbound;
        if (total < s->release.inventory_checks ||
            s->release.no_frame_reads != s->release.inventory_checks * 2 ||
            total > ((cp_u64)-1) / (2 * (CP_TABLE_BYTES - 20)) ||
            s->release.table_bytes_checked != total * (2 * (CP_TABLE_BYTES - 20)))
            return CP_BAD;
    }
    return inventory(s, a, o, c);
}
static int info(const struct cp_ops *o, void *c, struct cp_record *r,
                void *body, cp_u32 source, int bytes)
{
    cp_u32 actual_source = 0;
    int actual_bytes = 0;
    r->release_metadata_rc = o->message_info(c, body, &actual_source, &actual_bytes);
    if (!r->release_metadata_rc && (actual_source != source || actual_bytes != bytes))
        r->release_metadata_rc = CP_BAD;
    return r->release_metadata_rc;
}
static int interrupted(struct cp_state *s, const struct cp_ops *o, void *c, struct cp_record *r)
{
    r->release_interrupt_rc = o->interrupted(c);
    return r->release_interrupt_rc < 0 ? r->release_interrupt_rc :
        r->release_interrupt_rc || s->quarantined || (s->mp && (s->mp->pending || s->mp->quarantined)) ?
        CP_QUARANTINED : 0;
}
static int verify(const struct cp_state *s, const struct cp_release_state *expected)
{
    struct cp_release_state actual = s->release;
    actual.requested = s->release.requested; actual.suppressed = s->release.suppressed;
    actual.effective = s->release.effective; actual.deferred_outstanding = s->release.deferred_outstanding;
    actual.cookie_tag = s->release.cookie_tag;
    return state_read(s) || memcmp(&actual, expected, sizeof(actual)) ? CP_BAD : 0;
}
static int checkpoint(struct cp_state *s, const struct cp_actor *a, const struct cp_ops *o,
                      void *c, struct cp_record *r, void *body, const struct cp_release_state *expected)
{
    int rc = interrupted(s, o, c, r);
    if (!rc) rc = info(o, c, r, body, CP_RELEASE_SOURCE, r->size);
    if (!rc && (!cp_actor_equal(a, &r->actor) || guard(s, a) || memcmp(body, r->raw, (unsigned)r->size))) rc = CP_BAD;
    if (!rc) rc = r->readback_rc = verify(s, expected);
    return rc;
}
static int queue_ready(const struct cp_ops *o, void *c, struct cp_record *r)
{
    memset(&r->queue, 0, sizeof(r->queue));
    r->release_queue_native_rc = o->queue(c, CP_RELEASE_SOURCE, &r->queue);
    r->queue_rc = r->release_queue_native_rc;
    /* Original blocking receiver contributes one async waiter; shape does not pin its owner. */
    if (!r->queue_rc && (r->queue.async_callbacks > 1 || r->queue.broadcast ||
        r->queue.sync_callback || (r->queue.queued && r->queue.async_callbacks))) r->queue_rc = CP_BUSY;
    return r->queue_rc;
}
static int notification_query(struct cp_state *s,const struct cp_actor *a,cp_u32 qid,
                              cp_u32 source,void *body,int bytes,const struct cp_ops *o,
                              void *c,struct cp_record *r)
{
    struct cp_release_state *m=&s->release;
    unsigned i;
    int rc;
    if (!o || !o->read || !o->message_info || !o->release || !o->interrupted ||
        !o->dmm_identity || !body || bytes!=12 || source!=CP_RELEASE_SOURCE ||
        aliases(s,body,12) || memcmp(r->raw,"\5\0\245\100",4) || word(r->raw+8) ||
        m->notification_slots_known!=0x7fffu || m->notification_slot_writes!=15 ||
        m->notification_slot_readbacks!=15 || m->notification_checks==(cp_u64)-1 ||
        s->requests==(cp_u64)-1 || s->request_frees==(cp_u64)-1 || guard(s,a)) {
        r->release_stage=-40; return cp_record_fail(s,r,CP_BAD);
    }
    s->pending=1;
    rc=info(o,c,r,body,source,12);
    if (!rc) rc=interrupted(s,o,c,r);
    if (!rc && (guard(s,a) || m->notification_slots_known!=0x7fffu ||
        m->notification_slot_writes!=15 || m->notification_slot_readbacks!=15)) rc=CP_BAD;
    for (i=0;!rc && i<15;i++) {
        unsigned char value=m->notification_slots_active[i];
        /* Originalb6ece10 scans these15 bytes; all inactive selects index0,
         * outside40a5's130c notification mask. Active/unknown stays unsupported. */
        if (value || value!=m->notification_slots_active[i]) rc=CP_BAD;
    }
    if (!rc && memcmp(body,r->raw,12)) rc=CP_BAD;
    if (rc) { s->pending=0; r->release_stage=-41; return cp_record_fail(s,r,rc); }
    r->setter_rc=0; r->readback_rc=0; r->release_stage=40;
    r->request_owner=CP_OWNER_PROVIDER;
    rc=r->request_free_rc=o->release(c,qid,body);
    if (rc) r->request_owner=CP_OWNER_UNCERTAIN;
    else {
        r->request_owner=CP_OWNER_FREED;
        s->request_frees++; m->notification_checks++;
        rc=interrupted(s,o,c,r);
        if (!rc && (guard(s,a) || m->notification_slots_known!=0x7fffu ||
            m->notification_slot_writes!=15 || m->notification_slot_readbacks!=15)) rc=CP_BAD;
        for (i=0;!rc && i<15;i++)
            if (m->notification_slots_active[i]) rc=CP_BAD;
    }
    s->pending=0;
    if (rc) { r->control_uncertain=1; return cp_record_fail(s,r,rc); }
    s->last=*r;
    return 0;
}
static int reset_inventory(const struct cp_release_state *m)
{
    unsigned i;
    if (m->notification_slots_known!=0x7fffu || m->notification_slot_writes!=15 ||
        m->notification_slot_readbacks!=15 || m->reset_controls_known!=0x3fu ||
        m->reset_initial_writes!=6 || m->reset_initial_readbacks!=6 ||
        m->reset_ap_priority>1 || m->reset_issued>1 || m->reset_tail_pending>1)
        return CP_BAD;
    for (i=0;i<15;i++) {
        unsigned char value=m->notification_slots_active[i];
        if (value || value!=m->notification_slots_active[i]) return CP_BAD;
    }
    for (i=0;i<6;i++) {
        cp_u32 value=m->reset_controls[i];
        if (value!=m->reset_controls[i]) return CP_BAD;
    }
    return 0;
}
int cp_release_dispatch(struct cp_state *s, const struct cp_actor *a, int sync, cp_u32 qid,
                         cp_u32 source, void *body, int bytes, const struct cp_ops *o, void *c)
{
    static const unsigned char head[4] = {5, 0, 0x3d, 0x40};
    unsigned char reply_data[16] = {1, 0, 0x3d, 0x40, 0, 0, 0, 0, 0, 0xf0, 0, 0, 0xff, 0xff, 0xff, 0xff};
    struct cp_release_state before, expected;
    struct cp_record r;
    void *reply = NULL;
    cp_u64 previous;
    cp_u32 actual;
    int rc, stage=0, reset=0;
    unsigned reply_bytes=12, i;
    if (!cp_release_routed(s, qid)) return CP_BAD;
    previous = s->requests;
    cp_record_start(s, &r, a, sync, qid, source, body, bytes);
    /* Negative stages name the early refusal so one run identifies it. */
    if (s->quarantined) { r.release_stage=-1; return cp_record_fail(s, &r, CP_QUARANTINED); }
    if (s->pending) { r.release_stage=-2; return cp_record_fail(s, &r, CP_BUSY); }
    if (sync) {
        if (s->synchronous_rejected != (cp_u64)-1) s->synchronous_rejected++;
        r.release_stage=-3;
        return cp_record_fail(s, &r, CP_BAD);
    }
    if (body && bytes==12 && r.raw_bytes==12 && !memcmp(r.raw,"\5\0\245\100",4))
        return notification_query(s,a,qid,source,body,bytes,o,c,&r);
    if (body && bytes==12 && r.raw_bytes==12 && !memcmp(r.raw,"\5\0\76\100",4)) {
        reset=1; reply_bytes=16; reply_data[2]=0x3e;
    }
    if (!o || !o->read || !o->queue || !o->allocate || !o->source || !o->send ||
        !o->release || !o->interrupted || !o->message_info || !o->dmm_identity ||
        !body || bytes != (reset ? 12:16) || source != CP_RELEASE_SOURCE || aliases(s, body, (unsigned)bytes)) {
        r.release_stage=-4; return cp_record_fail(s, &r, CP_BAD); }
    { int why=release_guard_why(s,a);
      if (why) { r.release_stage=-(10+why); return cp_record_fail(s, &r, CP_BAD); } }
    if ((reset ? word(r.raw+8)!=0x00010f01u || reset_inventory(&s->release) ||
            s->release.reset_accepted==(cp_u64)-1 || s->release.reset_replies==(cp_u64)-1 ||
            s->release.reset_retired==(cp_u64)-1 :
        memcmp(r.raw, head, 4) || word(r.raw + 8) != 0x8000u ||
        r.raw[12] > 1 || r.raw[13] || r.raw[14] || r.raw[15]) ||
        previous == (cp_u64)-1 || s->replies == (cp_u64)-1 ||
        s->request_frees == (cp_u64)-1 || s->reply_frees == (cp_u64)-1 ||
        s->release.accepted == (cp_u64)-1 || s->release.reply_enqueued == (cp_u64)-1 ||
        s->release.request_retired == (cp_u64)-1) { r.release_stage=-6; return cp_record_fail(s, &r, CP_BAD); }
    before = s->release; expected = before; s->pending = 1; stage=1;
    r.release_cookie = word(r.raw + 4);
    rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (!rc) rc = r.release_inventory_rc = inventory(s, a, o, c);
    if (rc) goto finish;
    stage=2;
    expected.inventory_checks = s->release.inventory_checks;
    expected.inventory_unbound = s->release.inventory_unbound;
    expected.no_frame_reads = s->release.no_frame_reads;
    expected.table_bytes_checked = s->release.table_bytes_checked;
    rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (rc) goto finish;
    stage=3;
    if (reset) {
        /* Originalb6ed5a8 resets six requested controls beforeb6f0d8c's16B ACK.
         * Its later arbiter tail is owned pending work, never resource completion. */
        rc=reset_inventory(&s->release);
        if (rc) goto finish;
        for (i=0;i<6;i++) {
            s->release.reset_controls[i]=0;
            if (s->release.reset_controls[i]) { rc=CP_BAD; goto finish; }
        }
        s->release.reset_ap_priority=1; s->release.reset_issued=1;
        s->release.reset_last_cookie=r.release_cookie;
        s->release.reset_tail_pending=1; s->release.reset_accepted++;
    } else {
        if (r.raw[12]) s->release.requested |= 0x8000u;
        else s->release.requested &= ~0x8000u;
        actual = s->release.requested;
        if (actual != (r.raw[12] ? before.requested | 0x8000u : before.requested & ~0x8000u) ||
            actual != s->release.requested) { rc = CP_BAD; goto finish; }
        s->release.effective = actual & ~s->release.suppressed;
        s->release.arbiter_pending = s->release.maintenance_pending = 1;
        s->release.accepted++;
    }
    stage=4;
    expected = s->release;
    r.setter_rc = 0;
    rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (!rc) rc = queue_ready(o, c, &r);
    if (rc) goto finish;
    stage=5;
    r.reply_bytes = reply_bytes;
    r.allocate_rc = o->allocate(c, source, &reply, reply_bytes);
    r.reply_pointer = (cp_u64)(unsigned long)reply;
    if (reply && (r.allocate_rc || overlaps(reply, reply_bytes, body, (unsigned)bytes) || aliases(s, reply, reply_bytes))) {
        r.reply_owner = CP_OWNER_UNCERTAIN; rc = r.allocate_rc ? r.allocate_rc : CP_BAD; goto finish;
    }
    if (reply) r.reply_owner = CP_OWNER_PROVIDER;
    rc = r.allocate_rc ? r.allocate_rc : reply ? 0 : CP_BAD;
    if (rc) goto finish;
    {
        cp_u32 allocated_source = 0;
        int allocated_bytes = 0;
        rc = r.release_metadata_rc = o->message_info(c, reply, &allocated_source, &allocated_bytes);
        if (!rc && allocated_bytes != (int)reply_bytes) rc = r.release_metadata_rc = CP_BAD;
        if (rc) { r.reply_owner = CP_OWNER_UNCERTAIN; goto finish; }
    }
    stage=6;
    memcpy(reply_data + 4, r.raw + 4, 4);
    memcpy(reply, reply_data, reply_bytes); o->source(c, reply, qid);
    rc = info(o, c, &r, reply, qid, (int)reply_bytes);
    if (!rc) rc = queue_ready(o, c, &r);
    if (!rc) rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (!rc) rc = r.release_inventory_rc = inventory(s, a, o, c);
    if (rc) goto finish;
    stage=7;
    expected.inventory_checks = s->release.inventory_checks;
    expected.inventory_unbound = s->release.inventory_unbound;
    expected.no_frame_reads = s->release.no_frame_reads;
    expected.table_bytes_checked = s->release.table_bytes_checked;
    rc = info(o, c, &r, reply, qid, (int)reply_bytes);
    if (!rc) rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (!rc && memcmp(reply, reply_data, reply_bytes)) rc = CP_BAD;
    if (rc) goto finish;
    stage=8;
    r.release_requested = s->release.requested; r.release_suppressed = s->release.suppressed;
    r.release_effective = s->release.effective;
    r.send_rc = o->send(c, source, reply); rc = r.send_rc;
    if (rc) goto finish;
    stage=9;
    r.published = 1; r.reply_owner = CP_OWNER_AP_QUEUE; s->replies++;
    if (reset) { s->release.reset_replies++; expected.reset_replies++; }
    else { s->release.reply_enqueued++; expected.reply_enqueued++; }
    r.request_owner = CP_OWNER_PROVIDER;
    rc = r.request_free_rc = o->release(c, qid, body);
    if (!rc) {
        r.request_owner = CP_OWNER_FREED; s->request_frees++;
        if (reset) { s->release.reset_retired++; expected.reset_retired++; }
        else { s->release.request_retired++; expected.request_retired++; }
    } else r.request_owner = CP_OWNER_UNCERTAIN;
    {
        int late = interrupted(s, o, c, &r);
        int check = guard(s, a);
        if (!check) check = r.readback_rc = verify(s, &expected);
        if (!rc) rc = late ? late : check;
        if (rc) r.control_uncertain = 1;
    }
finish:
    r.release_stage=stage;
    if (rc && !r.published) {
        if (reply && r.reply_owner == CP_OWNER_PROVIDER) {
            r.reply_free_rc = o->release(c, source, reply);
            if (!r.reply_free_rc) { r.reply_owner = CP_OWNER_FREED; s->reply_frees++; }
            else { r.reply_owner = CP_OWNER_UNCERTAIN; rc = r.reply_free_rc; }
        }
        s->release = before;
        s->release.requested = before.requested; s->release.suppressed = before.suppressed;
        s->release.effective = before.effective; s->release.deferred_outstanding = before.deferred_outstanding;
        s->release.cookie_tag = before.cookie_tag;
        r.rollback_rc = verify(s, &before);
        if (r.rollback_rc) { r.control_uncertain = 1; rc = r.rollback_rc; }
    }
    s->pending = 0;
    if (rc) return cp_record_fail(s, &r, rc);
    s->last = r;
    return 0;
}
