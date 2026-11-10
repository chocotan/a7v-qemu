/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"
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
int cp_cec_parameters_valid(const char *profile, int initial_power)
{
    return profile && ((!strcmp(profile, CP_CEC_DISABLED) && initial_power == -1) ||
           (!strcmp(profile, CP_CEC_PROFILE) && initial_power == 0));
}
int cp_cec_routed(const struct cp_state *s, cp_u32 qid)
{ return s && s->cec.enabled && qid == CP_CEC_QID; }

static int identity(const struct cp_state *s)
{
    const struct cp_cec_state *m = &s->cec;
    return m->enabled == 1 && m->owner == s && s->phase != CP_UNBOUND &&
        s->lease.generation && m->generation == s->lease.generation &&
        m->logical == s->lease.logical && m->physical == s->lease.physical &&
        m->bytes == s->lease.bytes && m->instance_generation == s->instance_generation &&
        m->initialized == 1 && !m->suspended && !m->status &&
        m->controller == &m->control && m->control.owner == s &&
        m->control.generation == m->generation && m->control.initialized == 1 ? 0 : CP_BAD;
}
/* Volatile loads consume the owned controller, independently of desired/request state. */
static int controller_read(const struct cp_state *s, unsigned *power)
{
    unsigned again;
    int rc = identity(s);
    if (rc) return rc;
    *power = s->cec.controller->power;
    again = s->cec.controller->power;
    return *power <= 1 && *power == again ? 0 : CP_BAD;
}
static int state_read(const struct cp_state *s, unsigned *power)
{
    const struct cp_cec_state *m = &s->cec;
    unsigned actual;
    int rc = controller_read(s, &actual);
    if (rc) return rc;
    if (m->known != 1 || (m->logical_state != CP_CEC_OFF && m->logical_state != CP_CEC_ON) ||
        m->desired_power != actual || m->applied_power != actual ||
        (unsigned)m->logical_state != actual) return CP_BAD;
    *power = (unsigned)m->logical_state;
    return 0;
}
int cp_cec_create(struct cp_state *s, const char *profile, int initial_power)
{
    static const struct cp_cec_state fresh;
    struct cp_cec_state *m;
    unsigned actual;
    if (!s || !cp_cec_parameters_valid(profile, initial_power) || s->phase != CP_BOUND ||
        !s->lease.generation || s->owner_bound || s->requests || s->pending || s->quarantined ||
        s->lease_published || memcmp(&s->cec, &fresh, sizeof(fresh))) return CP_BAD;
    if (!strcmp(profile, CP_CEC_DISABLED)) return 0;
    m = &s->cec;
    m->owner = s; m->generation = s->lease.generation;
    m->logical = s->lease.logical; m->physical = s->lease.physical; m->bytes = s->lease.bytes;
    m->instance_generation = s->instance_generation;
    m->enabled = 1; m->initialized = 1;
    m->control.owner = s; m->control.generation = m->generation; m->control.initialized = 1;
    m->controller = &m->control;
    /* Explicit virtual-profile startup; this does not infer a Sony CEC default. */
    m->controller->power = (unsigned)initial_power; m->initial_writes++;
    if (controller_read(s, &actual) || actual != (unsigned)initial_power) {
        *m = fresh;
        return CP_BAD;
    }
    m->initial_readbacks++;
    m->logical_state = CP_CEC_OFF; m->desired_power = actual; m->applied_power = actual;
    m->known = 1;
    return 0;
}
int cp_cec_get_power(struct cp_state *s, unsigned *power)
{
    unsigned actual;
    int rc;
    if (!s || !power || s->quarantined || s->cec.get_count == (cp_u64)-1 ||
        (s->owner_bound && (!cp_actor_equal(&s->owner, &s->owner) ||
         s->owner.tgid != current_tgid()))) return CP_BAD;
    rc = state_read(s, &actual);
    if (!rc) { s->cec.get_count++; *power = actual; }
    return rc;
}
static int guard(const struct cp_state *s, const struct cp_actor *a)
{
    unsigned power;
    return !cp_actor_equal(a, a) || a->tgid != current_tgid() ||
        (s->owner_bound && !cp_actor_equal(a, &s->owner)) ? CP_BAD : state_read(s, &power);
}
static int overlaps(const void *a, size_t an, const void *b, size_t bn)
{
    unsigned long x = (unsigned long)a, y = (unsigned long)b;
    return x > (unsigned long)-1 - an || y > (unsigned long)-1 - bn ||
           (x <= y ? y - x < an : x - y < bn);
}
static int verify(const struct cp_state *s, const struct cp_cec_state *expected)
{
    struct cp_cec_state actual = s->cec;
    unsigned power;
    actual.control.power = s->cec.control.power;
    return state_read(s, &power) || memcmp(&actual, expected, sizeof(actual)) ? CP_BAD : 0;
}
static int info(const struct cp_ops *o, void *c, struct cp_record *r,
                void *body, cp_u32 source, int bytes)
{
    cp_u32 actual_source = 0;
    int actual_bytes = 0;
    r->cec_metadata_rc = o->message_info(c, body, &actual_source, &actual_bytes);
    if (!r->cec_metadata_rc && (actual_source != source || actual_bytes != bytes))
        r->cec_metadata_rc = CP_BAD;
    return r->cec_metadata_rc;
}
static int interrupted(struct cp_state *s, const struct cp_ops *o, void *c, struct cp_record *r)
{
    r->cec_interrupt_rc = o->interrupted(c);
    return r->cec_interrupt_rc < 0 ? r->cec_interrupt_rc :
           r->cec_interrupt_rc || s->quarantined ? CP_QUARANTINED : 0;
}
static int checkpoint(struct cp_state *s, const struct cp_actor *a, const struct cp_ops *o,
                      void *c, struct cp_record *r, void *body, const struct cp_cec_state *expected)
{
    int rc = info(o, c, r, body, r->source, 12);
    if (!rc) rc = interrupted(s, o, c, r);
    if (!rc && !cp_actor_equal(a, &r->actor)) rc = CP_BAD;
    if (!rc) rc = guard(s, a);
    if (!rc) rc = r->readback_rc = verify(s, expected);
    if (!rc && memcmp(body, r->raw, 12)) rc = CP_BAD;
    return rc;
}
static int queue_ready(const struct cp_ops *o, void *c, struct cp_record *r)
{
    memset(&r->queue, 0, sizeof(r->queue));
    r->queue_rc = o->queue(c, r->source, &r->queue);
    if (!r->queue_rc && (r->queue.queued || r->queue.async_callbacks ||
        r->queue.broadcast || r->queue.sync_callback)) r->queue_rc = CP_BUSY;
    return r->queue_rc;
}

int cp_cec_dispatch(struct cp_state *s, const struct cp_actor *a, int sync, cp_u32 qid,
                    cp_u32 source, void *body, int bytes, const struct cp_ops *o, void *c)
{
    static const unsigned char header[8] = {0, 0, 1, 1, 12, 0, 1, 0};
    static const unsigned char reply_header[12] = {0, 0, 1, 0x81, 16, 0, 1, 0, 0, 0, 0, 0};
    struct cp_cec_state before, expected;
    struct cp_record r;
    cp_u64 previous_requests;
    unsigned actual;
    void *reply = NULL;
    int rc, changed = 0;
    if (!cp_cec_routed(s, qid)) return CP_BAD;
    previous_requests = s->requests;
    cp_record_start(s, &r, a, sync, qid, source, body, bytes);
    if (s->quarantined) return cp_record_fail(s, &r, CP_QUARANTINED);
    if (s->pending) return cp_record_fail(s, &r, CP_BUSY);
    if (sync) {
        if (s->synchronous_rejected != (cp_u64)-1) s->synchronous_rejected++;
        return cp_record_fail(s, &r, CP_BAD);
    }
    if (!o || !o->queue || !o->allocate || !o->source || !o->send || !o->release ||
        !o->interrupted || !o->message_info || !body || bytes != 12 ||
        source < 0x81cf6000u || source > 0x81cf6fffu || overlaps(body, 12, s, sizeof(*s)) ||
        guard(s, a) || memcmp(r.raw, header, 8) || r.raw[8] > 1 ||
        r.raw[9] || r.raw[10] || r.raw[11]) return cp_record_fail(s, &r, CP_BAD);
    if (previous_requests == (cp_u64)-1 || s->replies == (cp_u64)-1 ||
        s->request_frees == (cp_u64)-1 || s->reply_frees == (cp_u64)-1 ||
        s->cec.apply_count == (cp_u64)-1 || s->cec.control_readbacks == (cp_u64)-1 ||
        s->cec.get_count > (cp_u64)-1 - 2 || s->cec.commits == (cp_u64)-1 ||
        s->cec.rollbacks == (cp_u64)-1) return cp_record_fail(s, &r, CP_BAD);
    before = s->cec; expected = before;
    s->pending = 1;
    rc = checkpoint(s, a, o, c, &r, body, &before);
    if (rc) goto finish;
    changed = 1;
    s->cec.controller->power = r.raw[8]; s->cec.apply_count++;
    rc = r.setter_rc = controller_read(s, &actual);
    if (!rc) {
        s->cec.control_readbacks++;
        s->cec.desired_power = r.raw[8]; s->cec.applied_power = actual;
        s->cec.logical_state = actual ? CP_CEC_ON : CP_CEC_OFF;
        rc = r.readback_rc = cp_cec_get_power(s, &actual);
        if (!rc && actual != r.raw[8]) rc = r.readback_rc = CP_BAD;
    }
    if (rc) goto finish;
    expected = s->cec;
    rc = queue_ready(o, c, &r);
    if (rc) goto finish;
    r.reply_bytes = 16;
    r.allocate_rc = o->allocate(c, source, &reply, 16);
    r.reply_pointer = (cp_u64)(unsigned long)reply;
    if (reply && (r.allocate_rc || overlaps(reply, 16, body, 12) ||
        overlaps(reply, 16, s, sizeof(*s)))) {
        r.reply_owner = CP_OWNER_UNCERTAIN;
        rc = r.allocate_rc ? r.allocate_rc : CP_BAD;
        goto finish;
    }
    if (reply) r.reply_owner = CP_OWNER_PROVIDER;
    rc = r.allocate_rc ? r.allocate_rc : reply ? 0 : CP_BAD;
    if (rc) goto finish;
    {
        cp_u32 allocated_source = 0;
        int allocated_bytes = 0;
        rc = r.cec_metadata_rc = o->message_info(c, reply, &allocated_source, &allocated_bytes);
        if (!rc && allocated_bytes != 16) rc = r.cec_metadata_rc = CP_BAD;
        if (rc) { r.reply_owner = CP_OWNER_UNCERTAIN; goto finish; }
    }
    memcpy(reply, reply_header, 12); memset((unsigned char *)reply + 12, 0, 4);
    ((unsigned char *)reply)[12] = (unsigned char)actual;
    o->source(c, reply, CP_CEC_QID);
    rc = info(o, c, &r, reply, CP_CEC_QID, 16);
    if (!rc) rc = queue_ready(o, c, &r);
    if (!rc) rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (!rc) rc = r.readback_rc = cp_cec_get_power(s, &actual);
    if (!rc) {
        expected.get_count++;
        if (memcmp(reply, reply_header, 12) || ((unsigned char *)reply)[12] != actual ||
            memcmp((unsigned char *)reply + 13, "\0\0\0", 3)) rc = CP_BAD;
    }
    if (!rc) rc = info(o, c, &r, reply, CP_CEC_QID, 16);
    if (!rc) rc = checkpoint(s, a, o, c, &r, body, &expected);
    if (rc) goto finish;
    r.send_rc = o->send(c, source, reply);
    rc = r.send_rc;
    if (rc) goto finish;
    r.published = 1; r.reply_owner = CP_OWNER_AP_QUEUE; s->replies++;
    s->cec.commits++; expected.commits++;
    if (!s->owner_bound) { s->owner = r.actor; s->owner_bound = 1; }
    /* Once published, neither request-free failure nor late interruption can undo POWER. */
    r.request_owner = CP_OWNER_PROVIDER;
    rc = r.request_free_rc = o->release(c, qid, body);
    if (!rc) { r.request_owner = CP_OWNER_FREED; s->request_frees++; }
    else r.request_owner = CP_OWNER_UNCERTAIN;
    {
        int late = interrupted(s, o, c, &r);
        int check = guard(s, a);
        if (!check) check = r.readback_rc = verify(s, &expected);
        if (!rc) rc = late ? late : check;
        if (rc) r.control_uncertain = 1;
    }
finish:
    if (rc && !r.published) {
        if (reply && r.reply_owner == CP_OWNER_PROVIDER) {
            r.reply_free_rc = o->release(c, source, reply);
            if (!r.reply_free_rc) { r.reply_owner = CP_OWNER_FREED; s->reply_frees++; }
            else { r.reply_owner = CP_OWNER_UNCERTAIN; rc = r.reply_free_rc; }
        }
        if (changed || memcmp(&s->cec, &before, sizeof(before))) {
            s->cec = before; s->cec.control.power = before.control.power;
            r.rollback_rc = verify(s, &before);
            if (r.rollback_rc) { r.control_uncertain = 1; rc = r.rollback_rc; }
            else s->cec.rollbacks++;
        }
    }
    s->pending = 0;
    if (rc) return cp_record_fail(s, &r, rc);
    s->last = r;
    return 0;
}
