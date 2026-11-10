/* SPDX-License-Identifier: GPL-2.0-only */
#include "mp_state.h"

int cp_mp_parameters_valid(const char *profile, int boot_byte)
{
    return profile && (!strcmp(profile, CP_MP_DISABLED) ||
           (!strcmp(profile, MPS_SPARSE_PROFILE) && boot_byte >= 0 && boot_byte <= 255));
}
int cp_mp_routed(const struct cp_state *s, cp_u32 qid)
{ return s && s->mp && s->mp->enabled && qid == MPS_QID; }

static int resources(const struct cp_state *s, const struct cp_ops *o, void *c)
{
    struct da_identity id;
    struct cp_hdmi_values hdmi;
    int rc;
    if (!s || s->phase == CP_UNBOUND || !s->lease.generation || !s->audio.enabled ||
        !s->display_enabled || !o || !o->dmm_identity || !o->message_info ||
        !o->allocate || !o->source || !o->send || !o->release || !o->queue || !o->interrupted)
        return CP_BAD;
    rc = cp_hdmi_readback(s, &hdmi);
    if (!rc) rc = o->dmm_identity(c, &id);
    if (!rc && (!id.instance || memcmp(&id, &s->audio.identity, sizeof(id)))) rc = CP_BAD;
    return rc;
}
int cp_mp_create(struct cp_state *s, struct cp_mp_state *m, const char *profile, int boot_byte,
                 const struct cp_ops *o, void *c)
{
    int rc;
    if (!s || s->mp || !cp_mp_parameters_valid(profile, boot_byte)) return CP_BAD;
    if (!strcmp(profile, CP_MP_DISABLED)) return 0;
    if (!m || m->enabled || s->requests || s->pending) return CP_BAD;
    rc = resources(s, o, c); if (rc) return rc;
    memset(m, 0, sizeof(*m));
    m->parent = s; m->lease = s->lease; m->boot_byte = (cp_u32)boot_byte;
    m->identity.instance = s->audio.identity.instance;
    m->identity.generation = s->lease.generation;
    m->enabled = 1; s->mp = m;
    return 0;
}
static int read_registry(void *c, struct mps_registry *out)
{ memcpy(out, &((struct cp_mp_state *)c)->registry, sizeof(*out)); return 0; }
static int interrupted(struct cp_state *s, const struct cp_ops *o, void *c)
{
    return s->quarantined || s->mp->quarantined ||
           (o->mp_interrupted ? o->mp_interrupted(c) : o->interrupted(c));
}
static int guard(struct cp_state *s, const struct cp_actor *a, const struct cp_ops *o, void *c)
{
    struct cp_mp_state *m = s->mp;
    cp_u64 registered = 0;
    unsigned model;
    int rc;
    if (!m || m->parent != s || !m->enabled || !m->bound || !s->owner_bound ||
        !cp_actor_equal(a, &s->owner) || !cp_actor_equal(a, &m->actor) ||
        memcmp(&m->lease, &s->lease, sizeof(m->lease)) ||
        m->identity.instance != s->audio.identity.instance ||
        m->identity.generation != s->lease.generation || m->identity.actor != a->leader_cookie ||
        m->control_owner.instance != m->identity.instance ||
        m->control_owner.generation != m->identity.generation ||
        m->control_owner.actor != m->identity.actor) return CP_BAD;
    if (m->registry.profile != MPS_VIRTUAL_UI_SPARSE ||
        m->participant_known != (cp_u64)-1) return CP_BAD;
    for (model = 0; model < MPS_PRIMARY_SLOTS; ++model)
        if (m->registry.slots[model].presence == MPS_SLOT_PRESENT)
            registered |= (cp_u64)1 << model;
    if (registered != m->participant_registered || registered != 0x1c80u) return CP_BAD;
    rc = mps_no_frame_read(&m->no_frame, 7, &m->model_work.first);
    if (!rc) rc = mps_no_frame_read(&m->no_frame, 7, &m->model_work.second);
    if (!rc && (memcmp(&m->model_work.first, &m->model_work.second, sizeof(m->model_work.first)) ||
        !mps_identity_equal(&m->model_work.first.identity, &m->identity) ||
        m->registry.slots[7].presence != MPS_SLOT_PRESENT ||
        m->registry.slots[7].origin != MPS_FUNCTIONAL_SOURCE || !m->registry.slots[7].initialized ||
        m->registry.slots[7].bytes != 8 ||
        m->registry.slots[7].resource != m->model_work.first.resource ||
        m->registry.slots[7].revision != m->model_work.first.revision ||
        memcmp(m->registry.slots[7].payload, m->model_work.first.payload, 8))) rc = CP_BAD;
    if (rc) return rc;
    rc = resources(s, o, c);
    return rc ? rc : interrupted(s, o, c) ? CP_QUARANTINED : 0;
}
static int bind(struct cp_state *s, const struct cp_actor *a, const struct cp_ops *o, void *c)
{
    struct cp_mp_state *m = s->mp;
    int rc;
    if (!cp_actor_equal(a, a) || (s->owner_bound && !cp_actor_equal(a, &s->owner)) ||
        m->parent != s || memcmp(&m->lease, &s->lease, sizeof(m->lease))) return CP_BAD;
    rc = resources(s, o, c); if (rc) return rc;
    if (!m->bound) {
        struct mps_model_reader no_frame_reader = {mps_no_frame_read, &m->no_frame};
        struct mps_stop stop;
        if (m->identity.instance != s->audio.identity.instance ||
            m->identity.generation != s->lease.generation) return CP_BAD;
        m->identity.actor = a->leader_cookie;
        m->control_owner = (struct mpc_owner){m->identity.instance, m->identity.generation, m->identity.actor};
        rc = mps_initialize_profile(&m->registry, &m->identity, MPS_VIRTUAL_UI_SPARSE);
        if (!rc) rc = mps_no_frame_initialize(&m->no_frame, &m->identity);
        if (!rc) rc = mps_update_from_source(&m->registry, &m->identity, 7,
                                             &no_frame_reader, &m->model_work, &stop);
        if (!rc) rc = mpc_initialize(&m->control, &m->control_owner, MPC_PROFILE, m->boot_byte);
        if (rc) return rc;
        m->registry.control_state = m->control.current_state;
        /* This virtual inventory registers only7/10/11/12; other IDs are unregistered,
         * independently of the physical CP's28 registrations. */
        m->participant_known = (cp_u64)-1;
        m->participant_registered = 0x1c80u;
        m->actor = *a; m->bound = 1;
        if (!s->owner_bound) { s->owner = *a; s->owner_bound = 1; }
    }
    return guard(s, a, o, c);
}
static void start(struct cp_mp_state *m, struct cp_mp_record *r, const struct cp_actor *a,
                   int sync, cp_u32 qid, cp_u32 src, void *body, int bytes)
{
    struct cp_record *e = &r->external;
    memset(r, 0, sizeof(*r)); e->sequence = ++m->requests;
    if (a) e->actor = *a;
    e->qid = qid; e->source = src; e->size = bytes; e->synchronous = sync;
    e->request_pointer = (cp_u64)(unsigned long)body;
    e->request_owner = body ? CP_OWNER_CALLER : CP_OWNER_NONE;
    e->raw_bytes = body ? cp_record_prefix_bytes(qid, bytes, body) : 0;
    if (e->raw_bytes) memcpy(e->raw, body, e->raw_bytes);
    e->queue_rc = e->allocate_rc = e->send_rc = e->request_free_rc = e->reply_free_rc = CP_NOT_CALLED;
    e->rollback_rc = e->publish_rc = e->setter_rc = e->readback_rc = CP_NOT_CALLED;
    r->internal_allocate_rc = r->internal_free_rc = r->metadata_rc = CP_NOT_CALLED;
    r->preflight_rc = r->control_rc = r->control_readback_rc = r->queue_native_rc = CP_NOT_CALLED;
}
static int fail(struct cp_mp_state *m, struct cp_mp_record *r, int rc)
{
    if (!rc) rc = CP_BAD;
    r->external.error = rc; m->rejected++;
    if (!m->quarantined) m->first_failure = *r;
    m->quarantined = 1; m->last = *r;
    return rc;
}
int cp_mp_refuse(struct cp_state *s, const struct cp_actor *a, int sync, cp_u32 qid,
                 cp_u32 src, void *body, int bytes, int error)
{
    struct cp_mp_record r;
    if (!s || !s->mp) return CP_BAD;
    start(s->mp, &r, a, sync, qid, src, body, bytes);
    return fail(s->mp, &r, error);
}
static int overlaps(const void *a, size_t an, const void *b, size_t bn)
{
    unsigned long x = (unsigned long)a, y = (unsigned long)b;
    return x <= y ? y - x < an : x - y < bn;
}
static int allocated(struct cp_state *s, struct cp_mp_record *r, const struct cp_ops *o,
                      void *c, cp_u32 qid, void **out, unsigned bytes, void *request, unsigned request_bytes,
                      void *other, unsigned other_bytes, int *native_rc, enum cp_owner *owner)
{
    cp_u32 actual_source;
    int actual_bytes, rc;
    *out = NULL;
    *native_rc = o->allocate(c, qid, out, bytes);
    if (*out && (*native_rc || overlaps(*out, bytes, request, request_bytes) ||
        overlaps(*out, bytes, s, sizeof(*s)) || overlaps(*out, bytes, s->mp, sizeof(*s->mp)) ||
        (other && overlaps(*out, bytes, other, other_bytes)))) {
        /* An aliased or failed non-NULL allocation has no trustworthy release lease. */
        *owner = CP_OWNER_UNCERTAIN; r->allocation_uncertain = 1;
        if (other && overlaps(*out, bytes, other, other_bytes)) r->internal_owner = CP_OWNER_UNCERTAIN;
        return *native_rc ? *native_rc : CP_BAD;
    }
    if (*native_rc || !*out) return *native_rc ? *native_rc : CP_BAD;
    *owner = CP_OWNER_PROVIDER;
    rc = o->message_info(c, *out, &actual_source, &actual_bytes);
    if (rc || actual_bytes != (int)bytes) {
        *owner = CP_OWNER_UNCERTAIN; r->allocation_uncertain = 1;
        return rc ? rc : CP_BAD;
    }
    return 0;
}
static int info(const struct cp_ops *o, void *c, void *body, cp_u32 src, int bytes)
{
    cp_u32 actual_source = 0; int actual_bytes = 0, rc;
    rc = o->message_info(c, body, &actual_source, &actual_bytes);
    return rc ? rc : actual_source == src && actual_bytes == bytes ? 0 : CP_BAD;
}
static int queue_ready(const struct cp_ops *o, void *c, struct cp_mp_record *r)
{
    struct cp_record *e = &r->external;
    memset(&e->queue, 0, sizeof(e->queue));
    r->queue_native_rc = o->queue(c, MPS_DESTINATION, &e->queue);
    e->queue_rc = r->queue_native_rc;
    /* Original rcv_msg_tmo waiter counts as one async; backlog has no waiter. */
    if (!e->queue_rc && (e->queue.async_callbacks > 1 || e->queue.broadcast || e->queue.sync_callback ||
        (e->queue.queued && e->queue.async_callbacks))) e->queue_rc = CP_BUSY;
    return e->queue_rc;
}
static int control_read(struct cp_mp_state *m, struct mpc_control *out)
{
    struct mpc_control second;
    int rc = mpc_readback(&m->control, &m->control_owner, out);
    if (!rc) rc = mpc_readback(&m->control, &m->control_owner, &second);
    if (!rc && memcmp(out, &second, sizeof(second))) rc = CP_BAD;
    return rc;
}
static int recheck(struct cp_state *s, const struct cp_actor *a, const struct cp_ops *o, void *c,
                    const struct mpc_control *before, void *internal, void *reply)
{
    struct cp_mp_state *m = s->mp;
    struct mpc_control actual;
    struct mps_reader reader = {read_registry, m}; struct mps_stop stop;
    int rc = guard(s, a, o, c);
    if (!rc) rc = mps_read_twice(&m->identity, &reader, &m->work, &stop);
    if (!rc && memcmp(&m->work.first, &m->frozen, sizeof(m->frozen))) rc = CP_BAD;
    if (!rc) rc = control_read(m, &actual);
    if (!rc && memcmp(&actual, before, sizeof(actual))) rc = CP_BAD;
    if (!rc) rc = info(o, c, internal, MPC_SOURCE, 4);
    if (!rc && memcmp(internal, "\3\0\0\0", 4)) rc = CP_BAD;
    if (!rc) rc = info(o, c, reply, MPS_QID, CP_MP_BYTES);
    if (!rc) {
        memcpy(m->readback, reply, CP_MP_BYTES);
        if (memcmp(m->readback, m->snapshot, CP_MP_BYTES)) rc = CP_BAD;
    }
    return rc;
}
static int update_valid(cp_u32 src,const void *body,int bytes)
{
    static const cp_u32 models[7]={16,20,21,22,25,26,27};
    static const cp_u32 sizes[7]={628,20,16,24,12,4,16};
    const unsigned char *p=body;
    unsigned at=8,i;
    cp_u32 header[2];
    if (src!=CP_MP_UPDATE_SOURCE || !body || bytes!=CP_MP_UPDATE_BYTES) return 0;
    memcpy(header,p,8);
    if (header[0] || header[1]!=CP_MP_UPDATE_DECLARED_BYTES) return 0;
    for (i=0;i<7;i++) {
        memcpy(header,p+at,8);
        if (header[0]!=models[i] || header[1]!=sizes[i]) return 0;
        at+=8+sizes[i];
    }
    return at==CP_MP_UPDATE_BYTES;
}
static int incoming_update(struct cp_state *s,const struct cp_actor *a,struct cp_mp_record *r,
                           void *body,const struct cp_ops *o,void *c)
{
    struct cp_mp_state *m=s->mp;
    struct cp_mp_update *u=&m->update;
    struct cp_record *e=&r->external;
    void *internal=NULL;
    unsigned at=8,index;
    int rc;
    r->metadata_rc=info(o,c,body,CP_MP_UPDATE_SOURCE,CP_MP_UPDATE_BYTES); rc=r->metadata_rc;
    if (rc) return fail(m,r,rc);
    r->control_rc=bind(s,a,o,c); rc=r->control_rc;
    if (rc) return fail(m,r,rc);
    /* afeb304/308 skips NULL participants before consulting the fullsync flag.
     * The sparse virtual profile explicitly has none for these seven AP models. */
    r->flag_before=m->registry.fullsync_flag;
    r->state_before=m->control.current_state;
    if (!((r->flag_before==0 && r->state_before==MPC_INIT) ||
          (r->flag_before==1 && r->state_before==MPC_WAIT_FINAL_SCREEN)) ||
        u->active || u->received==(cp_u64)-1 || u->committed==(cp_u64)-1 ||
        u->copied_records>(cp_u64)-8 || u->consumer_returns>(cp_u64)-8) {
        r->control_readback_rc=CP_BAD; return fail(m,r,CP_BAD);
    }
    m->pending=1; u->active=1; u->received++; u->records_consumed=0;
    memcpy(u->wire,body,CP_MP_UPDATE_BYTES); u->bytes=CP_MP_UPDATE_BYTES;
    if (!update_valid(e->source,u->wire,(int)u->bytes)) { rc=CP_BAD; goto done; }
    for (index=0;index<7;index++) {
        cp_u32 model,bytes;
        memcpy(&model,u->wire+at,4); memcpy(&bytes,u->wire+at+4,4);
        rc=guard(s,a,o,c);
        if (!rc && (m->registry.fullsync_flag!=r->flag_before ||
                    m->control.current_state!=r->state_before)) rc=CP_BAD;
        if (!rc && memcmp(u->wire,body,CP_MP_UPDATE_BYTES)) rc=CP_BAD;
        if (rc) goto done;
        r->internal_owner=CP_OWNER_NONE; r->internal_pointer=0;
        rc=allocated(s,r,o,c,CP_MP_UPDATE_DESTINATION,&internal,bytes+8,body,CP_MP_UPDATE_BYTES,
                     NULL,0,&r->internal_allocate_rc,&r->internal_owner);
        r->internal_pointer=(cp_u64)(unsigned long)internal;
        if (rc) goto done;
        memcpy(internal,u->wire+at,bytes+8); o->source(c,internal,MPS_QID);
        u->metadata_rc=info(o,c,internal,MPS_QID,(int)bytes+8);
        r->metadata_rc=u->metadata_rc;
        u->readback_rc=memcmp(internal,u->wire+at,bytes+8) ? CP_BAD : 0;
        rc=u->metadata_rc ? u->metadata_rc : u->readback_rc;
        if (!rc) rc=guard(s,a,o,c);
        if (!rc && (m->registry.fullsync_flag!=r->flag_before || model==19 || model==24 ||
            !(m->participant_known & ((cp_u64)1<<model)) ||
            (m->participant_registered & ((cp_u64)1<<model)))) rc=CP_BAD;
        if (rc) goto done;
        r->internal_source=MPS_QID; r->internal_size=(int)bytes+8;
        u->copied_records++;
        /* Same-lock virtual receiver consumes this exact real OSAL allocation. */
        r->direct_consumer=1; u->consumer_returns++; u->records_consumed++;
        r->internal_free_rc=o->release(c,CP_MP_UPDATE_DESTINATION,internal);
        rc=r->internal_free_rc;
        if (rc) { r->internal_owner=CP_OWNER_UNCERTAIN; goto done; }
        r->internal_owner=CP_OWNER_FREED; m->internal_frees++; internal=NULL;
        at+=bytes+8;
    }
    if (memcmp(u->wire,body,CP_MP_UPDATE_BYTES) || interrupted(s,o,c)) { rc=CP_BAD; goto done; }
    e->request_owner=CP_OWNER_PROVIDER;
    e->request_free_rc=o->release(c,MPS_QID,body); rc=e->request_free_rc;
    if (rc) e->request_owner=CP_OWNER_UNCERTAIN;
    else { e->request_owner=CP_OWNER_FREED; m->request_frees++; u->committed++; }
done:
    if (internal && r->internal_owner==CP_OWNER_PROVIDER) {
        r->internal_free_rc=o->release(c,CP_MP_UPDATE_DESTINATION,internal);
        if (!r->internal_free_rc) { r->internal_owner=CP_OWNER_FREED; m->internal_frees++; }
        else { r->internal_owner=CP_OWNER_UNCERTAIN; rc=r->internal_free_rc; }
    }
    u->active=0; m->pending=0; r->flag_before=r->flag_after=m->registry.fullsync_flag;
    r->state_before=r->state_after=m->control.current_state;
    if (rc) return fail(m,r,rc);
    m->last=*r;
    return 0;
}
int cp_mp_dispatch(struct cp_state *s, const struct cp_actor *a, int sync, cp_u32 qid,
                   cp_u32 src, void *body, int bytes, const struct cp_ops *o, void *c)
{
    static const unsigned char op3[4] = {3, 0, 0, 0};
    struct cp_mp_state *m;
    struct cp_mp_record r; struct cp_record *e = &r.external;
    struct mpc_control before, expected, actual;
    struct mps_reader reader; struct mps_stop stop;
    void *internal = NULL, *reply = NULL;
    unsigned written = 0; int rc, flag_changed = 0;
    if (!cp_mp_routed(s, qid) || !o) return CP_BAD;
    m = s->mp; start(m, &r, a, sync, qid, src, body, bytes);
    if (m->quarantined) return fail(m, &r, CP_QUARANTINED);
    if (m->pending || s->pending) return fail(m, &r, CP_BUSY);
    if (!sync && body && bytes==CP_MP_UPDATE_BYTES) {
        if (!m->update.bytes) {
            memcpy(m->update.wire,body,CP_MP_UPDATE_BYTES); m->update.bytes=CP_MP_UPDATE_BYTES;
        }
        r.preflight_rc=update_valid(src,body,bytes) ? 0 : CP_BAD;
        if (!r.preflight_rc) return incoming_update(s,a,&r,body,o,c);
    }
    if (!mps_request_valid(qid, src, sync, body, bytes > 0 ? (unsigned)bytes : 0))
        return fail(m, &r, CP_BAD);
    rc = bind(s, a, o, c); if (rc) return fail(m, &r, rc);
    m->pending = 1; reader = (struct mps_reader){read_registry, m};
    r.flag_before = m->registry.fullsync_flag;
    rc = control_read(m, &before); if (rc) goto done;
    r.state_before = before.current_state; r.control_revision_before = before.revision;
    if (m->registry.fullsync_flag > 1 || m->registry.control_state != before.current_state) { rc = CP_BAD; goto done; }
    rc = allocated(s, &r, o, c, MPC_QID, &internal, 4, body, 8, NULL, 0,
                   &r.internal_allocate_rc, &r.internal_owner);
    r.internal_pointer = (cp_u64)(unsigned long)internal; if (rc) goto done;
    memcpy(internal, op3, 4); o->source(c, internal, MPC_SOURCE);
    r.metadata_rc = o->message_info(c, internal, &r.internal_source, &r.internal_size);
    rc = r.metadata_rc;
    if (!rc && (r.internal_source != MPC_SOURCE || r.internal_size != 4)) rc = CP_BAD;
    if (rc) goto done;
    expected = before;
    r.preflight_rc = mpc_consume_op3(&expected, &m->control_owner, MPC_QID,
                                     r.internal_source, 0, internal, (size_t)r.internal_size);
    rc = r.preflight_rc; if (rc) goto done;
    /* Original afeb186 sets the routing flag before allocating the fullsync reply. */
    m->registry.fullsync_flag = 1; flag_changed = 1;
    rc = mps_encode_snapshot(&m->identity, &reader, &m->work, m->snapshot,
                             sizeof(m->snapshot), &written, &stop);
    if (!rc && (written != CP_MP_BYTES || m->registry.profile != MPS_VIRTUAL_UI_SPARSE)) rc = CP_BAD;
    if (!rc) rc = mps_validate_records(m->snapshot, written, &r.model_mask);
    if (!rc && r.model_mask != ((1u << 7) | (1u << 10) | (1u << 11) | (1u << 12))) rc = CP_BAD;
    if (rc) goto done;
    m->frozen = m->work.first; r.registry_revision = m->frozen.revision;
    e->reply_bytes = written;
    rc = allocated(s, &r, o, c, MPS_DESTINATION, &reply, written, body, 8, internal, 4,
                   &e->allocate_rc, &e->reply_owner);
    e->reply_pointer = (cp_u64)(unsigned long)reply; if (rc) goto done;
    memcpy(reply, m->snapshot, written); o->source(c, reply, MPS_QID);
    e->readback_rc = recheck(s, a, o, c, &before, internal, reply); rc = e->readback_rc;
    if (!rc) rc = queue_ready(o, c, &r);
    if (!rc) rc = recheck(s, a, o, c, &before, internal, reply);
    if (!rc) rc = queue_ready(o, c, &r);
    if (!rc) rc = recheck(s, a, o, c, &before, internal, reply);
    if (rc) goto done;
    e->send_rc = o->send(c, MPS_DESTINATION, reply); rc = e->send_rc;
    if (rc) goto done;
    e->published = 1; e->reply_owner = CP_OWNER_AP_QUEUE; m->replies++;
    /* No public high9 send here: this is a direct finite receiver under the same lock. */
    rc = guard(s, a, o, c); if (rc) goto done;
    rc = control_read(m, &actual);
    if (!rc && memcmp(&actual, &before, sizeof(actual))) rc = CP_BAD;
    if (!rc) rc = info(o, c, internal, MPC_SOURCE, 4);
    if (rc) goto done;
    r.direct_consumer = 1;
    r.control_rc = mpc_consume_op3(&m->control, &m->control_owner, MPC_QID,
                                   r.internal_source, 0, internal, (size_t)r.internal_size);
    rc = r.control_rc; if (rc) goto done;
    r.control_readback_rc = control_read(m, &actual); rc = r.control_readback_rc;
    if (!rc && memcmp(&actual, &expected, sizeof(actual))) rc = r.control_readback_rc = CP_BAD;
    if (rc) { e->control_uncertain = 1; goto done; }
    r.state_after = actual.current_state; r.control_revision_after = actual.revision;
    m->registry.control_state = actual.current_state;
    r.internal_free_rc = o->release(c, MPC_QID, internal); rc = r.internal_free_rc;
    if (!rc) { r.internal_owner = CP_OWNER_FREED; m->internal_frees++; }
    if (rc) goto done;
    if (interrupted(s, o, c)) { rc = CP_QUARANTINED; goto done; }
    e->request_owner = CP_OWNER_PROVIDER;
    e->request_free_rc = o->release(c, qid, body); rc = e->request_free_rc;
    if (!rc) { e->request_owner = CP_OWNER_FREED; m->request_frees++; }
    else e->request_owner = CP_OWNER_UNCERTAIN;
done:
    if (!e->published) {
        if (e->reply_owner == CP_OWNER_PROVIDER) {
            e->reply_free_rc = o->release(c, MPS_DESTINATION, reply);
            if (!e->reply_free_rc) { e->reply_owner = CP_OWNER_FREED; m->reply_frees++; }
            else rc = e->reply_free_rc;
        }
        if (r.internal_owner == CP_OWNER_PROVIDER) {
            r.internal_free_rc = o->release(c, MPC_QID, internal);
            if (!r.internal_free_rc) { r.internal_owner = CP_OWNER_FREED; m->internal_frees++; }
            else rc = r.internal_free_rc;
        }
        if (flag_changed) {
            m->registry.fullsync_flag = r.flag_before;
            e->rollback_rc = mps_read_twice(&m->identity, &reader, &m->work, &stop);
            if (!e->rollback_rc && (m->work.first.fullsync_flag != r.flag_before ||
                m->work.second.fullsync_flag != r.flag_before)) e->rollback_rc = CP_BAD;
            if (e->rollback_rc) { e->control_uncertain = 1; rc = e->rollback_rc; }
        }
    }
    r.flag_after = m->registry.fullsync_flag;
    r.state_after = m->control.current_state; r.control_revision_after = m->control.revision;
    m->pending = 0;
    if (rc) return fail(m, &r, rc);
    m->last = r; return 0;
}
